#include "wdt.h"
#include "sdkconfig.h"
#include "esp_task_wdt.h"
#include "esp_system.h"
#include "esp_log.h"

static const char *TAG __attribute__((unused)) = "wdt";
static bool s_active;

void wdt_begin(void)
{
#if CONFIG_HS_WATCHDOG
    const esp_task_wdt_config_t cfg = {
        .timeout_ms = CONFIG_HS_WDT_TIMEOUT_S * 1000,
        .idle_core_mask = 0,
        .trigger_panic = true,
    };
    if (esp_task_wdt_reconfigure(&cfg) != ESP_OK) {
        esp_task_wdt_init(&cfg);
    }
    if (esp_task_wdt_add(NULL) == ESP_OK) {
        s_active = true;
        ESP_LOGI(TAG, "Watchdog armed (%d s)", CONFIG_HS_WDT_TIMEOUT_S);
    }
#endif
}

void wdt_feed(void)
{
    if (s_active) esp_task_wdt_reset();
}

void wdt_end(void)
{
    if (s_active) {
        esp_task_wdt_delete(NULL);
        s_active = false;
    }
}

const char *wdt_reset_reason_str(void)
{
    switch (esp_reset_reason()) {
    case ESP_RST_POWERON:   return "power-on";
    case ESP_RST_EXT:       return "external";
    case ESP_RST_SW:        return "software";
    case ESP_RST_PANIC:     return "panic";
    case ESP_RST_INT_WDT:   return "interrupt-watchdog";
    case ESP_RST_TASK_WDT:  return "task-watchdog";
    case ESP_RST_WDT:       return "watchdog";
    case ESP_RST_DEEPSLEEP: return "deep-sleep";
    case ESP_RST_BROWNOUT:  return "brown-out";
    case ESP_RST_SDIO:      return "sdio";
    default:                return "unknown";
    }
}

bool wdt_reset_was_abnormal(void)
{
    switch (esp_reset_reason()) {
    case ESP_RST_PANIC: case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:   case ESP_RST_BROWNOUT:
        return true;
    default:
        return false;
    }
}
