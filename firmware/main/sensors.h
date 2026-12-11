/*
 * sensors.h – I²C sensor drivers: SHT45, MAX17043, DS3231.
 * Each *_present() probes the bus so a node runs with whatever is fitted.
 */
#pragma once

#include <stdbool.h>
#include <time.h>
#include "esp_err.h"

/* ── Sensirion SHT45 (0x44) – high-precision, CRC-checked ────────────────── */
bool      sht45_present(void);
esp_err_t sht45_read(float *temp_c, float *rh_pct);

/* ── Maxim MAX17043 fuel gauge (0x36) ────────────────────────────────────── */
bool      max17043_present(void);
esp_err_t max17043_read(float *voltage_v, float *soc_pct);

/* ── Maxim DS3231 RTC (0x68) – stores UTC ────────────────────────────────── */
bool      ds3231_present(void);
/* Reads UTC time. *osf = oscillator-stop flag (time not trustworthy). */
esp_err_t ds3231_get(time_t *utc, bool *osf);
/* Writes UTC time and clears the oscillator-stop flag. */
esp_err_t ds3231_set(time_t utc);

