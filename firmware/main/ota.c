#include "ota.h"
#include "logic.h"
#include "storage.h"
#include "wdt.h"
#include "hs_config.h"

#include <string.h>
#include <ctype.h>
#include "esp_app_desc.h"
#include "esp_ota_ops.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_system.h"
#if CONFIG_HS_OTA
#include "esp_http_client.h"
#include "esp_https_ota.h"
#include "esp_crt_bundle.h"
#endif

static const char *TAG = "ota";

#if CONFIG_HS_OTA
/* Version that failed to install: not retried until a newer one appears. */
RTC_NOINIT_ATTR static char s_failed_version[16];
#endif

const char *ota_running_version(void)
{
    return esp_app_get_description()->version;
}

void ota_mark_valid(void)
{
    esp_ota_img_states_t st;
    const esp_partition_t *running = esp_ota_get_running_partition();
    if (esp_ota_get_state_partition(running, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
        esp_ota_mark_app_valid_cancel_rollback();
        ESP_LOGI(TAG, "new firmware %s confirmed", ota_running_version());
    }
}

#if CONFIG_HS_OTA
static bool fetch_remote_version(char *out, size_t len)
{
    const esp_http_client_config_t cfg = {
        .url = CONFIG_HS_OTA_VERSION_URL,
        .timeout_ms = HS_HTTP_TIMEOUT_MS,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = 4096,
        .buffer_size_tx = 2048,
        .max_redirection_count = 5,
    };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    bool ok = false;

    /* Follow GitHub's redirects manually with open/fetch so the body can be read. */
    for (int hop = 0; hop < 5; hop++) {
        if (esp_http_client_open(c, 0) != ESP_OK) break;
        esp_http_client_fetch_headers(c);
        const int status = esp_http_client_get_status_code(c);
        if (status >= 300 && status < 400) {
            esp_http_client_flush_response(c, NULL);
            esp_http_client_close(c);
            if (esp_http_client_set_redirection(c) != ESP_OK) break;
            continue;
        }
        if (status == 200) {
            const int n = esp_http_client_read(c, out, (int)len - 1);
            if (n > 0) {
                out[n] = '\0';
                for (int i = n - 1; i >= 0 && isspace((unsigned char)out[i]); i--) out[i] = '\0';
                ok = out[0] != '\0';
            }
        }
        break;
    }
    esp_http_client_close(c);
    esp_http_client_cleanup(c);
    return ok;
}

static esp_err_t http_init_cb(esp_http_client_handle_t c)
{
    (void)c;
    wdt_feed();
    return ESP_OK;
}
#endif

void ota_check_and_update(void)
{
#if CONFIG_HS_OTA
    char remote[16] = { 0 };
    if (!fetch_remote_version(remote, sizeof(remote))) {
        ESP_LOGW(TAG, "could not read version.txt");
        return;
    }
    const char *local = ota_running_version();
    if (!logic_version_newer(remote, local)) {
        ESP_LOGI(TAG, "up to date (%s, latest %s)", local, remote);
        return;
    }
    if (strncmp(remote, s_failed_version, sizeof(s_failed_version)) == 0) {
        ESP_LOGW(TAG, "%s failed before, skipping", remote);
        return;
    }

    ESP_LOGI(TAG, "updating %s -> %s", local, remote);
    storage_log_event("OTA update %s -> %s", local, remote);

    const esp_http_client_config_t http = {
        .url = CONFIG_HS_OTA_BIN_URL,
        .timeout_ms = HS_HTTP_TIMEOUT_MS,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = 4096,
        .buffer_size_tx = 2048,
        .keep_alive_enable = true,
    };
    esp_https_ota_config_t cfg = {
        .http_config = &http,
        .http_client_init_cb = http_init_cb,
    };

    esp_https_ota_handle_t h = NULL;
    esp_err_t err = esp_https_ota_begin(&cfg, &h);
    while (err == ESP_OK) {
        err = esp_https_ota_perform(h);
        wdt_feed();
        if (err != ESP_ERR_HTTPS_OTA_IN_PROGRESS) break;
    }
    if (err == ESP_OK && esp_https_ota_is_complete_data_received(h)) {
        err = esp_https_ota_finish(h);           /* verifies the image */
        if (err == ESP_OK) {
            storage_log_event("OTA installed %s, rebooting", remote);
            storage_unmount();
            esp_restart();
        }
    } else if (h) {
        esp_https_ota_abort(h);
    }
    strlcpy(s_failed_version, remote, sizeof(s_failed_version));
    ESP_LOGE(TAG, "update failed: %s", esp_err_to_name(err));
    storage_log_event("OTA %s failed: %s", remote, esp_err_to_name(err));
#endif
}
