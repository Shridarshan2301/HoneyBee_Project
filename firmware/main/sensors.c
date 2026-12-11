#include "sensors.h"
#include "i2c_bus.h"
#include "logic.h"

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

static const char *TAG = "sensors";

#define SHT45_ADDR     0x44
#define MAX17043_ADDR  0x36
#define DS3231_ADDR    0x68

/* ── SHT45 ──────────────────────────────────────────────────────────────── */

bool sht45_present(void) { return i2c_bus_probe(SHT45_ADDR); }

esp_err_t sht45_read(float *temp_c, float *rh_pct)
{
    const uint8_t cmd = 0xFD;                       /* measure, high precision */
    uint8_t rx[6];

    for (int attempt = 0; attempt < 3; attempt++) {
        esp_err_t err = i2c_bus_write(SHT45_ADDR, &cmd, 1);
        if (err != ESP_OK) continue;
        vTaskDelay(pdMS_TO_TICKS(12));
        err = i2c_bus_read(SHT45_ADDR, rx, sizeof(rx));
        if (err != ESP_OK) continue;
        if (logic_crc8(rx, 2) != rx[2] || logic_crc8(rx + 3, 2) != rx[5]) {
            ESP_LOGW(TAG, "SHT45 CRC mismatch (attempt %d)", attempt + 1);
            continue;
        }
        const uint16_t t_raw  = (uint16_t)((rx[0] << 8) | rx[1]);
        const uint16_t rh_raw = (uint16_t)((rx[3] << 8) | rx[4]);
        float rh = -6.0f + 125.0f * rh_raw / 65535.0f;
        if (rh < 0.0f)   rh = 0.0f;
        if (rh > 100.0f) rh = 100.0f;
        *temp_c = -45.0f + 175.0f * t_raw / 65535.0f;
        *rh_pct = rh;
        return ESP_OK;
    }
    return ESP_FAIL;
}

/* ── MAX17043 ───────────────────────────────────────────────────────────── */

bool max17043_present(void) { return i2c_bus_probe(MAX17043_ADDR); }

static esp_err_t max_reg(uint8_t reg, uint16_t *out)
{
    uint8_t rx[2];
    esp_err_t err = i2c_bus_write_read(MAX17043_ADDR, &reg, 1, rx, 2);
    if (err == ESP_OK) *out = (uint16_t)((rx[0] << 8) | rx[1]);
    return err;
}

esp_err_t max17043_read(float *voltage_v, float *soc_pct)
{
    uint16_t vcell, soc;
    esp_err_t err = max_reg(0x02, &vcell);
    if (err == ESP_OK) err = max_reg(0x04, &soc);
    if (err != ESP_OK) return err;
    *voltage_v = (vcell >> 4) * 0.00125f;           /* 1.25 mV per LSB */
    float s = (soc >> 8) + (soc & 0xFF) / 256.0f;
    *soc_pct = (s > 100.0f) ? 100.0f : s;
    return ESP_OK;
}

/* ── DS3231 ─────────────────────────────────────────────────────────────── */

static uint8_t bcd2bin(uint8_t v) { return (uint8_t)((v >> 4) * 10 + (v & 0x0F)); }
static uint8_t bin2bcd(uint8_t v) { return (uint8_t)(((v / 10) << 4) | (v % 10)); }

/* Days since 1970-01-01 for a civil date (UTC, no time-zone involvement). */
static long days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    const long era = (y >= 0 ? y : y - 399) / 400;
    const long yoe = y - era * 400;
    const long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

bool ds3231_present(void) { return i2c_bus_probe(DS3231_ADDR); }

esp_err_t ds3231_get(time_t *utc, bool *osf)
{
    uint8_t reg = 0x00, r[7];
    esp_err_t err = i2c_bus_write_read(DS3231_ADDR, &reg, 1, r, sizeof(r));
    if (err != ESP_OK) return err;

    uint8_t sreg = 0x0F, status = 0;
    err = i2c_bus_write_read(DS3231_ADDR, &sreg, 1, &status, 1);
    if (err != ESP_OK) return err;
    *osf = (status & 0x80) != 0;

    const int sec  = bcd2bin(r[0] & 0x7F);
    const int min  = bcd2bin(r[1] & 0x7F);
    const int hour = bcd2bin(r[2] & 0x3F);          /* 24-hour mode */
    const int day  = bcd2bin(r[4] & 0x3F);
    const int mon  = bcd2bin(r[5] & 0x1F);
    const int year = 2000 + bcd2bin(r[6]);

    if (mon < 1 || mon > 12 || day < 1 || day > 31 || hour > 23 || min > 59 || sec > 59) {
        return ESP_ERR_INVALID_RESPONSE;
    }
    *utc = (time_t)(days_from_civil(year, mon, day) * 86400L + hour * 3600L + min * 60L + sec);
    return ESP_OK;
}

esp_err_t ds3231_set(time_t utc)
{
    struct tm t;
    gmtime_r(&utc, &t);
    const uint8_t buf[8] = {
        0x00,
        bin2bcd((uint8_t)t.tm_sec), bin2bcd((uint8_t)t.tm_min), bin2bcd((uint8_t)t.tm_hour),
        bin2bcd((uint8_t)(t.tm_wday + 1)), bin2bcd((uint8_t)t.tm_mday),
        bin2bcd((uint8_t)(t.tm_mon + 1)), bin2bcd((uint8_t)(t.tm_year - 100)),
    };
    esp_err_t err = i2c_bus_write(DS3231_ADDR, buf, sizeof(buf));
    if (err != ESP_OK) return err;

    /* Clear the oscillator-stop flag (bit 7 of the status register). */
    uint8_t sreg = 0x0F, status = 0;
    err = i2c_bus_write_read(DS3231_ADDR, &sreg, 1, &status, 1);
    if (err != ESP_OK) return err;
    const uint8_t clr[2] = { 0x0F, (uint8_t)(status & ~0x80) };
    return i2c_bus_write(DS3231_ADDR, clr, 2);
}
