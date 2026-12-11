#include "hs_clock.h"
#include "sensors.h"
#include "net.h"
#include "creds.h"
#include "wdt.h"
#include "hs_config.h"

#include <stdlib.h>
#include <time.h>
#include <sys/time.h>
#include "esp_netif_sntp.h"
#include "esp_log.h"

static const char *TAG = "clock";

#define VALID_AFTER  1704067200   /* 2024-01-01 00:00:00 UTC */

static bool s_rtc_present;

static bool time_valid(time_t t) { return t > VALID_AFTER; }

static void set_system_time(time_t t)
{
    const struct timeval tv = { .tv_sec = t, .tv_usec = 0 };
    settimeofday(&tv, NULL);
}

bool clock_rtc_present(void) { return s_rtc_present; }

const char *clock_source_str(clock_source_t s)
{
    switch (s) {
    case CLOCK_DS3231:   return "DS3231";
    case CLOCK_INTERNAL: return "ESP32 internal RTC";
    case CLOCK_NTP:      return "NTP";
    default:             return "none";
    }
}

bool clock_sync_ntp(void)
{
    if (!net_is_up()) return false;

    esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG(CONFIG_HS_NTP_SERVER);
    if (esp_netif_sntp_init(&cfg) != ESP_OK) return false;

    bool ok = esp_netif_sntp_sync_wait(pdMS_TO_TICKS(15000)) == ESP_OK;
    esp_netif_sntp_deinit();
    wdt_feed();

    if (ok && time_valid(time(NULL))) {
        if (s_rtc_present) ds3231_set(time(NULL));
        ESP_LOGI(TAG, "NTP sync ok%s", s_rtc_present ? ", DS3231 updated" : "");
        return true;
    }
    ESP_LOGW(TAG, "NTP sync failed");
    return false;
}

static bool try_ntp(void)
{
    if (!creds_have_wifi()) return false;
    const bool was_up = net_is_up();
    bool ok = (was_up || net_connect()) && clock_sync_ntp();
    if (!was_up) net_off();
    return ok;
}

clock_source_t clock_init(bool cold_boot)
{
    setenv("TZ", CONFIG_HS_TZ, 1);
    tzset();

    s_rtc_present = ds3231_present();
    clock_source_t src = CLOCK_NONE;

    if (s_rtc_present) {
        time_t utc; bool osf = true;
        if (ds3231_get(&utc, &osf) == ESP_OK && !osf && time_valid(utc)) {
            set_system_time(utc);
            src = CLOCK_DS3231;
        } else {
            ESP_LOGW(TAG, "DS3231 time not trusted (osf=%d)", osf);
        }
    } else {
        ESP_LOGW(TAG, "DS3231 not found: falling back to the ESP32 clock");
    }

    if (src == CLOCK_NONE && time_valid(time(NULL))) {
        src = CLOCK_INTERNAL;
        if (s_rtc_present) ds3231_set(time(NULL));   /* repair the RTC */
    }

    /* After a power-on, correct drift (and old local-time RTC settings). */
    if ((src == CLOCK_NONE || cold_boot) && try_ntp()) {
        src = CLOCK_NTP;
    }

    ESP_LOGI(TAG, "time source: %s", clock_source_str(src));
    return src;
}
