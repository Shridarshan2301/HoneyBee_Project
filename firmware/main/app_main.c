/*
 * HiveSense – multi-sensor beehive monitor (ESP32-S3, ESP-IDF)
 *
 * Every wake-up is one complete, stateless cycle that ends in deep sleep:
 *
 *   power rail on → battery check → trusted time → SD card → day/night window
 *   → scheduled tasks (audio, load, climate, battery) → upload cycle
 *   → counters saved → rail off and held → deep sleep
 *
 * State that must survive deep sleep lives in RTC memory; the boot counter
 * and tare offset are also mirrored to the SD card to survive power loss.
 */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <time.h>

#include "nvs_flash.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_system.h"

#include "hs_config.h"
#include "logic.h"
#include "power.h"
#include "wdt.h"
#include "i2c_bus.h"
#include "sensors.h"
#include "loadcell.h"
#include "mic.h"
#include "storage.h"
#include "hs_clock.h"
#include "scheduler.h"
#include "creds.h"
#include "net.h"
#include "report.h"
#include "ota.h"

static const char *TAG = "hivesense";

/* ── State kept across deep sleep ───────────────────────────────────────── */
RTC_DATA_ATTR static uint32_t s_boot;           /* cycle counter (modular clock)  */
RTC_DATA_ATTR static bool     s_boot_valid;
RTC_DATA_ATTR static uint32_t s_faults;         /* consecutive fault cycles       */
RTC_DATA_ATTR static bool     s_batt_low;       /* low-battery latch              */
#if CONFIG_HS_NIGHT_SLEEP
RTC_DATA_ATTR static bool     s_night;          /* currently in night sleep       */
#endif

/* ── Helpers ────────────────────────────────────────────────────────────── */

static void shutdown_and_sleep(uint32_t seconds) __attribute__((noreturn));
static void shutdown_and_sleep(uint32_t seconds)
{
    net_off();
    storage_unmount();
    i2c_bus_deinit();
    power_deep_sleep(seconds);
}

/* Clock or SD fault: no data is written; retry with exponential back-off. */
static void retry_later(const char *reason) __attribute__((noreturn));
static void retry_later(const char *reason)
{
    const uint32_t wait = logic_backoff_s(s_faults, CONFIG_HS_RETRY_BASE_S, CONFIG_HS_RETRY_MAX_S);
    s_faults++;
    ESP_LOGE(TAG, "fault: %s; retry #%lu in %lu s", reason,
             (unsigned long)s_faults, (unsigned long)wait);
    storage_log_event("fault: %s, retry in %lu s", reason, (unsigned long)wait);
    shutdown_and_sleep(wait);
}

static void battery_detail(char *buf, size_t len, float v, float soc)
{
    snprintf(buf, len, "Battery: %.3f V, %.1f %%\r\nFirmware: %s", v, soc, ota_running_version());
}

/* ── Step: battery (before anything power-hungry) ───────────────────────── */

static void check_battery(float *v_out, float *soc_out)
{
    *v_out = NAN; *soc_out = NAN;
    if (!max17043_present()) { ESP_LOGW(TAG, "fuel gauge not found: battery check skipped"); return; }

    float v, soc;
    if (max17043_read(&v, &soc) != ESP_OK) return;
    *v_out = v; *soc_out = soc;
    ESP_LOGI(TAG, "battery %.3f V, %.1f %%", v, soc);

    const bool was_low = s_batt_low;
    s_batt_low = logic_battery_latch(was_low, (int)(v * 1000.0f),
                                     CONFIG_HS_BATT_CUTOFF_MV, CONFIG_HS_BATT_RESUME_MV);
    char detail[128];
    battery_detail(detail, sizeof(detail), v, soc);

    if (!was_low && s_batt_low) {
        storage_mount();                                  /* best effort, for the log */
        storage_log_event("low battery %.3f V: logging paused", v);
        report_status(STATUS_LOW_BATTERY, detail);
    } else if (was_low && !s_batt_low) {
        storage_mount();
        storage_log_event("battery recovered %.3f V: logging resumed", v);
        report_status(STATUS_BATTERY_OK, detail);
    }
    if (s_batt_low) shutdown_and_sleep(CONFIG_HS_LOWBATT_RECHECK_S);
}

/* ── Step: night window ─────────────────────────────────────────────────── */

static void check_night(float v, float soc)
{
#if CONFIG_HS_NIGHT_SLEEP
    const uint32_t wait = scheduler_night_sleep_s();
    char detail[160];
    battery_detail(detail, sizeof(detail), v, soc);

    if (wait > 0) {
        if (!s_night) {
            s_night = true;
            storage_log_event("night: sleeping %lu s until sunrise", (unsigned long)wait);
            report_status(STATUS_NIGHT, detail);
        }
        shutdown_and_sleep(wait);
    }
    if (s_night) {
        s_night = false;
        storage_log_event("sunrise: logging resumed");
        report_status(STATUS_MORNING, detail);
    }
#else
    (void)v; (void)soc;
#endif
}

/* ── Tasks ──────────────────────────────────────────────────────────────── */

static void task_audio(bool queue_copy)
{
    time_t now = time(NULL);
    struct tm t;
    localtime_r(&now, &t);
    char name[32], path[96], ts[24];
    strftime(name, sizeof(name), "%Y%m%d_%H%M%S.wav", &t);
    snprintf(path, sizeof(path), HS_DIR_AUDIO "/%s", name);
    storage_timestamp(ts, sizeof(ts));

#if CONFIG_HS_AUDIO_FEATURES
    audio_features_t f = { 0 };
    audio_features_t *fp = &f;
#else
    audio_features_t *fp = NULL;
#endif
    const esp_err_t err = mic_record_wav(path, fp);
    if (err == ESP_ERR_NOT_FOUND) { ESP_LOGW(TAG, "microphone not detected: audio skipped"); return; }
    if (err != ESP_OK) { storage_log_event("audio recording failed"); return; }

#if CONFIG_HS_AUDIO_FEATURES
    if (f.valid) {
        char row[200];
        snprintf(row, sizeof(row), "%s,%s,%.2f,%.1f,%.1f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f",
                 ts, name, f.rms_dbfs, f.peak_hz, f.centroid_hz,
                 f.band_frac[0], f.band_frac[1], f.band_frac[2],
                 f.band_frac[3], f.band_frac[4], f.band_frac[5]);
        storage_record(HS_FILE_FEATURES, HS_TX_FEATURES, HS_HDR_FEATURES, row);
    }
#endif
    if (queue_copy) {
        char dst[96];
        snprintf(dst, sizeof(dst), HS_DIR_TX_AUDIO "/%s", name);
        storage_copy(path, dst);
    }
}

static void task_load(void)
{
    if (!hx711_present()) { ESP_LOGW(TAG, "HX711 not detected: load skipped"); return; }
    if (loadcell_prepare()) { ESP_LOGI(TAG, "tare cycle: no reading logged"); return; }

    float g; int32_t raw;
    if (loadcell_read(&g, &raw) != ESP_OK) { storage_log_event("load cell read failed"); return; }
    char ts[24], row[80];
    storage_timestamp(ts, sizeof(ts));
    snprintf(row, sizeof(row), "%s,%.1f,%ld", ts, g, (long)raw);
    storage_record(HS_FILE_LC, HS_TX_LC, HS_HDR_LC, row);
    ESP_LOGI(TAG, "weight %.1f g", g);
}

static void task_climate(void)
{
    if (!sht45_present()) { ESP_LOGW(TAG, "SHT45 not detected: climate skipped"); return; }
    float tc, rh;
    if (sht45_read(&tc, &rh) != ESP_OK) { storage_log_event("SHT45 read failed"); return; }
    char ts[24], row[64];
    storage_timestamp(ts, sizeof(ts));
    snprintf(row, sizeof(row), "%s,%.2f,%.2f", ts, tc, rh);
    storage_record(HS_FILE_SHT, HS_TX_SHT, HS_HDR_SHT, row);
    ESP_LOGI(TAG, "climate %.2f C, %.2f %%RH", tc, rh);
}

static void task_battery_log(float v, float soc)
{
    if (isnan(v)) return;
    char ts[24], row[64];
    storage_timestamp(ts, sizeof(ts));
    snprintf(row, sizeof(row), "%s,%.3f,%.1f", ts, v, soc);
    storage_record(HS_FILE_BATT, HS_TX_BATT, HS_HDR_BATT, row);
}

static void task_upload(void)
{
    if (!net_connect()) { storage_log_event("Wi-Fi unavailable: data kept in queue"); return; }
    clock_sync_ntp();
    report_upload_cycle();
    ota_check_and_update();                 /* reboots if an update is installed */
    net_off();
}

/* ── Entry point ────────────────────────────────────────────────────────── */

void app_main(void)
{
    const bool cold = !power_woke_from_sleep();

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    wdt_begin();
    ESP_LOGI(TAG, "HiveSense %s (%s), boot %lu, reset: %s", ota_running_version(),
             CONFIG_HS_DEVICE_ID, (unsigned long)s_boot, wdt_reset_reason_str());
    creds_load();

    /* 1. Power and battery */
    power_rail_on();
    i2c_bus_init();
    float v, soc;
    check_battery(&v, &soc);

    /* 2. Trusted time (no undated records) */
    const clock_source_t clk = clock_init(cold);
    if (clk == CLOCK_NONE) retry_later("no valid time source");

    /* 3. Storage */
    if (storage_mount() != ESP_OK) retry_later("SD card not available");

    if (!s_boot_valid) {
        int32_t stored = 0;
        s_boot = storage_read_int(HS_FILE_BOOTCOUNT, &stored) ? (uint32_t)stored : 0;
        s_boot_valid = true;
    }
    if (cold || wdt_reset_was_abnormal()) {
        storage_log_event("boot: fw %s, reset %s, time %s, rtc %s", ota_running_version(),
                          wdt_reset_reason_str(), clock_source_str(clk),
                          clock_rtc_present() ? "yes" : "missing");
    }
    if (s_faults > 0) {
        storage_log_event("recovered after %lu fault cycle(s)", (unsigned long)s_faults);
        s_faults = 0;
    }

    /* 4. Day / night */
    check_night(v, soc);

    /* 5. Scheduled tasks */
    const uint32_t b = s_boot;
    const bool upload_due = logic_due(b, CONFIG_HS_UPLOAD_EVERY);

    if (logic_due(b, CONFIG_HS_AUDIO_EVERY))   task_audio(upload_due);
    wdt_feed();
    if (logic_due(b, CONFIG_HS_LOAD_EVERY) || b == 0) task_load();
    wdt_feed();
    if (logic_due(b, CONFIG_HS_CLIMATE_EVERY)) { task_climate(); task_battery_log(v, soc); }
    wdt_feed();
    if (upload_due) task_upload();

    /* 6. Save state and sleep */
    s_boot++;
    storage_write_int(HS_FILE_BOOTCOUNT, (int32_t)s_boot);
    shutdown_and_sleep(CONFIG_HS_SLEEP_S);
}
