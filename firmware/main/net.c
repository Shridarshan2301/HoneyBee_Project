#include "net.h"
#include "creds.h"
#include "wdt.h"
#include "hs_config.h"

#include <string.h>
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

static const char *TAG = "net";

#define BIT_UP    BIT0
#define BIT_FAIL  BIT1

static EventGroupHandle_t s_ev;
static esp_netif_t *s_netif;
static bool s_started, s_up;
static int s_retries;

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        s_up = false;
        if (++s_retries <= 5) {
            esp_wifi_connect();
        } else {
            xEventGroupSetBits(s_ev, BIT_FAIL);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        s_up = true;
        s_retries = 0;
        xEventGroupSetBits(s_ev, BIT_UP);
    }
}

bool net_connect(void)
{
    if (s_up) return true;
    if (!creds_have_wifi()) { ESP_LOGW(TAG, "no Wi-Fi credentials"); return false; }

    static bool once;
    if (!once) {
        esp_netif_init();
        esp_event_loop_create_default();
        s_netif = esp_netif_create_default_wifi_sta();
        s_ev = xEventGroupCreate();
        esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL);
        esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL);
        once = true;
    }

    const wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    if (esp_wifi_init(&init) != ESP_OK) return false;
    esp_wifi_set_storage(WIFI_STORAGE_RAM);

    wifi_config_t wc = { 0 };
    strlcpy((char *)wc.sta.ssid, g_creds.wifi_ssid, sizeof(wc.sta.ssid));
    strlcpy((char *)wc.sta.password, g_creds.wifi_pass, sizeof(wc.sta.password));
    wc.sta.threshold.authmode = g_creds.wifi_pass[0] ? WIFI_AUTH_WPA_PSK : WIFI_AUTH_OPEN;

    xEventGroupClearBits(s_ev, BIT_UP | BIT_FAIL);
    s_retries = 0;
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_set_config(WIFI_IF_STA, &wc);
    if (esp_wifi_start() != ESP_OK) return false;
    s_started = true;

    ESP_LOGI(TAG, "connecting to \"%s\"", g_creds.wifi_ssid);
    const EventBits_t bits = xEventGroupWaitBits(s_ev, BIT_UP | BIT_FAIL, pdFALSE, pdFALSE,
                                                 pdMS_TO_TICKS(HS_WIFI_TIMEOUT_MS));
    wdt_feed();
    if (bits & BIT_UP) { ESP_LOGI(TAG, "connected"); return true; }

    ESP_LOGW(TAG, "connection failed");
    net_off();
    return false;
}

bool net_is_up(void) { return s_up; }

void net_off(void)
{
    if (!s_started) return;
    s_up = false;
    s_retries = 99;                 /* stop auto-reconnect */
    esp_wifi_disconnect();
    esp_wifi_stop();
    esp_wifi_deinit();
    s_started = false;
}
