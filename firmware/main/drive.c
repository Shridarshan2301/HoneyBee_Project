#include "drive.h"
#include "creds.h"
#include "logic.h"
#include "storage.h"
#include "wdt.h"
#include "hs_config.h"

#include <stdio.h>
#include <string.h>
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "mbedtls/base64.h"
#include "esp_log.h"

static const char *TAG = "drive";

#define RAW_CHUNK  3072                      /* multiple of 3 → no padding mid-stream */

static uint8_t s_raw[RAW_CHUNK];
static uint8_t s_b64[RAW_CHUNK / 3 * 4 + 4];

static esp_http_client_handle_t make_client(const char *url, esp_http_client_method_t m)
{
    const esp_http_client_config_t cfg = {
        .url = url,
        .method = m,
        .timeout_ms = HS_HTTP_TIMEOUT_MS,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .disable_auto_redirect = true,
        .buffer_size = 4096,                 /* Google sends large headers */
        .buffer_size_tx = 2048,
        .keep_alive_enable = false,
    };
    return esp_http_client_init(&cfg);
}

static bool write_all(esp_http_client_handle_t c, const char *data, int len)
{
    while (len > 0) {
        int n = esp_http_client_write(c, data, len);
        if (n <= 0) return false;
        data += n;
        len -= n;
    }
    return true;
}

/* Reads the response body and looks for "ok":true. */
static bool read_ok(esp_http_client_handle_t c)
{
    char body[384] = { 0 };
    int total = 0, n;
    while (total < (int)sizeof(body) - 1 &&
           (n = esp_http_client_read(c, body + total, sizeof(body) - 1 - total)) > 0) {
        total += n;
    }
    const bool ok = strstr(body, "\"ok\":true") != NULL;
    if (!ok) ESP_LOGW(TAG, "script replied: %.120s", body);
    return ok;
}

esp_err_t drive_upload_file(const char *path, const char *name, const char *kind)
{
    if (!creds_have_drive()) return ESP_ERR_INVALID_STATE;

    const long size = storage_file_size(path);
    if (size <= 0) return ESP_ERR_NOT_FOUND;

    char prefix[256];
    const int plen = snprintf(prefix, sizeof(prefix),
        "{\"token\":\"%s\",\"device\":\"%s\",\"kind\":\"%s\",\"name\":\"%s\",\"data\":\"",
        g_creds.drive_token, CONFIG_HS_DEVICE_ID, kind, name);
    static const char suffix[] = "\"}";
    if (plen <= 0 || plen >= (int)sizeof(prefix)) return ESP_ERR_INVALID_SIZE;

    const int content_len = plen + (int)logic_b64_len((uint32_t)size) + (int)strlen(suffix);

    FILE *f = fopen(path, "rb");
    if (!f) return ESP_FAIL;

    esp_http_client_handle_t c = make_client(g_creds.drive_url, HTTP_METHOD_POST);
    esp_http_client_set_header(c, "Content-Type", "application/json");

    esp_err_t err = esp_http_client_open(c, content_len);
    bool ok = (err == ESP_OK) && write_all(c, prefix, plen);

    long sent = 0;
    while (ok) {
        const size_t r = fread(s_raw, 1, sizeof(s_raw), f);
        if (r == 0) break;
        size_t olen = 0;
        mbedtls_base64_encode(s_b64, sizeof(s_b64), &olen, s_raw, r);
        ok = write_all(c, (const char *)s_b64, (int)olen);
        sent += (long)r;
        wdt_feed();
    }
    fclose(f);
    ok = ok && sent == size && write_all(c, suffix, (int)strlen(suffix));

    int status = -1;
    if (ok) {
        esp_http_client_fetch_headers(c);
        status = esp_http_client_get_status_code(c);
    }

    bool confirmed = false;
    if (ok && (status == 301 || status == 302 || status == 303)) {
        /* Apps Script answers with a redirect to the stored response. */
        esp_http_client_flush_response(c, NULL);
        esp_http_client_close(c);
        if (esp_http_client_set_redirection(c) == ESP_OK) {
            esp_http_client_set_method(c, HTTP_METHOD_GET);
            esp_http_client_delete_header(c, "Content-Type");
            if (esp_http_client_open(c, 0) == ESP_OK) {
                esp_http_client_fetch_headers(c);
                status = esp_http_client_get_status_code(c);
                confirmed = (status == 200) && read_ok(c);
            }
        }
    } else if (ok && status == 200) {
        confirmed = read_ok(c);
    }
    wdt_feed();

    esp_http_client_close(c);
    esp_http_client_cleanup(c);

    if (!confirmed) {
        ESP_LOGW(TAG, "%s not confirmed (HTTP %d)", name, status);
        return ESP_FAIL;
    }
    ESP_LOGI(TAG, "%s uploaded (%ld bytes)", name, size);
    return ESP_OK;
}
