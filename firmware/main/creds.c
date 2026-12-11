#include "creds.h"
#include "sdkconfig.h"

#include <string.h>
#include "nvs.h"
#include "esp_log.h"

static const char *TAG = "creds";

hs_creds_t g_creds;

bool creds_is_placeholder(const char *v)
{
    if (!v || !v[0]) return true;
    static const char *const marks[] = {
        "YOUR_", "XXXXXXXX", "xxxx xxxx", "your_sender@", "your_recipient@",
        "a-long-random-string",
    };
    for (size_t i = 0; i < sizeof(marks) / sizeof(marks[0]); i++) {
        if (strstr(v, marks[i])) return true;
    }
    return false;
}

static void sync_one(nvs_handle_t h, const char *key, const char *built_in, char *out, size_t len)
{
    out[0] = '\0';
    if (!creds_is_placeholder(built_in)) {
        strlcpy(out, built_in, len);
        char stored[200] = { 0 };
        size_t sl = sizeof(stored);
        if (nvs_get_str(h, key, stored, &sl) != ESP_OK || strcmp(stored, built_in) != 0) {
            nvs_set_str(h, key, built_in);
            ESP_LOGI(TAG, "%s stored in NVS", key);
        }
        return;
    }
    size_t l = len;
    if (nvs_get_str(h, key, out, &l) != ESP_OK) out[0] = '\0';
}

void creds_load(void)
{
    nvs_handle_t h;
    if (nvs_open("hivesense", NVS_READWRITE, &h) != ESP_OK) {
        ESP_LOGE(TAG, "NVS open failed");
        return;
    }
#define SYNC(key, cfg, field) sync_one(h, key, cfg, g_creds.field, sizeof(g_creds.field))
    SYNC("wifi_ssid",   CONFIG_HS_WIFI_SSID,   wifi_ssid);
    SYNC("wifi_pass",   CONFIG_HS_WIFI_PASS,   wifi_pass);
    SYNC("drive_url",   CONFIG_HS_DRIVE_URL,   drive_url);
    SYNC("drive_token", CONFIG_HS_DRIVE_TOKEN, drive_token);
    SYNC("smtp_user",   CONFIG_HS_SMTP_USER,   smtp_user);
    SYNC("smtp_pass",   CONFIG_HS_SMTP_PASS,   smtp_pass);
    SYNC("mail_to",     CONFIG_HS_MAIL_TO,     mail_to);
#undef SYNC
    nvs_commit(h);
    nvs_close(h);

    ESP_LOGI(TAG, "wifi:%s drive:%s smtp:%s",
             creds_have_wifi() ? "yes" : "no",
             creds_have_drive() ? "yes" : "no",
             creds_have_smtp() ? "yes" : "no");
}

bool creds_have_wifi(void)  { return g_creds.wifi_ssid[0] != '\0'; }
bool creds_have_drive(void) { return g_creds.drive_url[0] != '\0' && g_creds.drive_token[0] != '\0'; }
bool creds_have_smtp(void)
{
    return g_creds.smtp_user[0] && g_creds.smtp_pass[0] && g_creds.mail_to[0];
}
