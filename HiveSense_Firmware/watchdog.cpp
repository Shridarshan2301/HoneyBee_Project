#include "watchdog.h"
#include <esp_task_wdt.h>
#include <esp_system.h>

static bool s_wdtActive = false;

void wdt_begin() {
#if ENABLE_WATCHDOG
    esp_task_wdt_config_t cfg = {};
    cfg.timeout_ms     = (uint32_t)WDT_TIMEOUT_SEC * 1000UL;
    cfg.idle_core_mask = 0;          // only watch the tasks we subscribe
    cfg.trigger_panic  = true;       // panic → reset

    // The Arduino core may already have initialised the TWDT.
    esp_err_t err = esp_task_wdt_reconfigure(&cfg);
    if (err == ESP_ERR_INVALID_STATE) err = esp_task_wdt_init(&cfg);
    if (err != ESP_OK) {
        Serial.printf("[WDT] WARN: init failed: %s\n", esp_err_to_name(err));
        return;
    }
    if (esp_task_wdt_add(NULL) == ESP_OK) {
        s_wdtActive = true;
        Serial.printf("[WDT] Armed (%d s)\n", WDT_TIMEOUT_SEC);
    }
#endif
}

void wdt_feed() {
    if (s_wdtActive) esp_task_wdt_reset();
}

void wdt_end() {
    if (s_wdtActive) {
        esp_task_wdt_delete(NULL);
        s_wdtActive = false;
    }
}

const char* resetReasonStr() {
    switch (esp_reset_reason()) {
        case ESP_RST_POWERON:   return "power_on";
        case ESP_RST_EXT:       return "external";
        case ESP_RST_SW:        return "software";
        case ESP_RST_PANIC:     return "panic";
        case ESP_RST_INT_WDT:   return "int_watchdog";
        case ESP_RST_TASK_WDT:  return "task_watchdog";
        case ESP_RST_WDT:       return "other_watchdog";
        case ESP_RST_DEEPSLEEP: return "deep_sleep";
        case ESP_RST_BROWNOUT:  return "brownout";
        case ESP_RST_SDIO:      return "sdio";
        default:                return "unknown";
    }
}

bool resetWasAbnormal() {
    switch (esp_reset_reason()) {
        case ESP_RST_PANIC:
        case ESP_RST_INT_WDT:
        case ESP_RST_TASK_WDT:
        case ESP_RST_WDT:
        case ESP_RST_BROWNOUT:
            return true;
        default:
            return false;
    }
}
