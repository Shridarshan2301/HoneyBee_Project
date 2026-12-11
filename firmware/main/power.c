#include "power.h"
#include "wdt.h"
#include "ota.h"
#include "hs_config.h"

#include "driver/gpio.h"
#include "esp_sleep.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "power";

void power_rail_on(void)
{
    const gpio_num_t pin = (gpio_num_t)CONFIG_HS_PIN_RAIL;
    gpio_hold_dis(pin);                       /* release the sleep latch */
    gpio_reset_pin(pin);
    gpio_set_direction(pin, GPIO_MODE_OUTPUT);
    gpio_set_level(pin, 1);
    vTaskDelay(pdMS_TO_TICKS(200));           /* let sensors power up    */
}

void power_rail_off(void)
{
    const gpio_num_t pin = (gpio_num_t)CONFIG_HS_PIN_RAIL;
    gpio_set_direction(pin, GPIO_MODE_OUTPUT);
    gpio_set_level(pin, 0);
    gpio_pulldown_en(pin);
    gpio_hold_en(pin);                        /* keep LOW through deep sleep */
#if SOC_GPIO_SUPPORT_HOLD_IO_IN_DSLP && !SOC_GPIO_SUPPORT_HOLD_SINGLE_IO_IN_DSLP
    gpio_deep_sleep_hold_en();
#endif
}

void power_deep_sleep(uint32_t seconds)
{
    if (seconds < 1) seconds = 1;
    ESP_LOGI(TAG, "Deep sleep for %lu s", (unsigned long)seconds);
    ota_mark_valid();                         /* reached a controlled sleep */
    wdt_end();
    power_rail_off();
    esp_sleep_enable_timer_wakeup((uint64_t)seconds * 1000000ULL);
    esp_deep_sleep_start();
}

bool power_woke_from_sleep(void)
{
    return esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER;
}
