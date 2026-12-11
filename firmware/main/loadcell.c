#include "loadcell.h"
#include "storage.h"
#include "wdt.h"
#include "hs_config.h"

#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "loadcell";

#define PIN_DOUT ((gpio_num_t)CONFIG_HS_PIN_HX_DOUT)
#define PIN_SCK  ((gpio_num_t)CONFIG_HS_PIN_HX_SCK)

RTC_DATA_ATTR static int32_t s_offset;
RTC_DATA_ATTR static bool    s_offset_ready;

static bool s_gpio_ready;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

static void hx_gpio_init(void)
{
    if (s_gpio_ready) return;
    gpio_reset_pin(PIN_SCK);
    gpio_set_direction(PIN_SCK, GPIO_MODE_OUTPUT);
    gpio_set_level(PIN_SCK, 0);
    gpio_reset_pin(PIN_DOUT);
    gpio_set_direction(PIN_DOUT, GPIO_MODE_INPUT);
    gpio_pullup_en(PIN_DOUT);
    s_gpio_ready = true;
}

static bool wait_ready(uint32_t timeout_ms)
{
    const int64_t end = esp_timer_get_time() + (int64_t)timeout_ms * 1000;
    while (gpio_get_level(PIN_DOUT) != 0) {
        if (esp_timer_get_time() > end) return false;
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    return true;
}

static esp_err_t read_once(int32_t *out)
{
    if (!wait_ready(1000)) return ESP_ERR_TIMEOUT;

    uint32_t v = 0;
    taskENTER_CRITICAL(&s_mux);                   /* timing-critical: < 60 µs high */
    for (int i = 0; i < 24; i++) {
        gpio_set_level(PIN_SCK, 1);
        esp_rom_delay_us(1);
        v = (v << 1) | (uint32_t)gpio_get_level(PIN_DOUT);
        gpio_set_level(PIN_SCK, 0);
        esp_rom_delay_us(1);
    }
    gpio_set_level(PIN_SCK, 1);                   /* 25th pulse: channel A, gain 128 */
    esp_rom_delay_us(1);
    gpio_set_level(PIN_SCK, 0);
    taskEXIT_CRITICAL(&s_mux);

    if (v & 0x800000) v |= 0xFF000000;            /* sign-extend 24 → 32 bit */
    *out = (int32_t)v;
    return ESP_OK;
}

bool hx711_present(void)
{
    hx_gpio_init();
    return wait_ready(1000);
}

esp_err_t hx711_read_average(int samples, int32_t *avg)
{
    hx_gpio_init();
    if (samples < 1) samples = 1;
    int64_t sum = 0;
    int good = 0;
    for (int i = 0; i < samples; i++) {
        int32_t v;
        if (read_once(&v) == ESP_OK) { sum += v; good++; }
        wdt_feed();
    }
    if (good == 0) return ESP_ERR_TIMEOUT;
    *avg = (int32_t)(sum / good);
    return ESP_OK;
}

bool loadcell_prepare(void)
{
    if (s_offset_ready) return false;

    int32_t stored;
    if (storage_read_int(HS_FILE_LC_OFFSET, &stored)) {
        s_offset = stored;
        s_offset_ready = true;
        ESP_LOGI(TAG, "Tare offset restored from SD: %ld", (long)s_offset);
        return false;
    }

    ESP_LOGI(TAG, "No tare offset yet: taring (keep the scale empty)");
    int32_t avg;
    if (hx711_read_average(10, &avg) != ESP_OK) return false;
    s_offset = avg;
    s_offset_ready = true;
    storage_write_int(HS_FILE_LC_OFFSET, s_offset);
    storage_log_event("load cell tared, offset %ld", (long)s_offset);
    return true;
}

esp_err_t loadcell_read(float *grams, int32_t *raw)
{
    int32_t avg;
    esp_err_t err = hx711_read_average(CONFIG_HS_LC_SAMPLES, &avg);
    if (err != ESP_OK) return err;
    *raw = avg;
    *grams = (float)(avg - s_offset) / hs_lc_scale();
    return ESP_OK;
}
