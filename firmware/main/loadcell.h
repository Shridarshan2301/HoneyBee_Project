/*
 * loadcell.h – HX711 24-bit ADC (bit-banged, channel A, gain 128) and the
 * tare / calibration logic. The tare offset is kept in RTC memory (survives
 * deep sleep) and mirrored to /LoadCell/offset.txt (survives power loss).
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

bool      hx711_present(void);                 /* DOUT goes ready within 1 s */
esp_err_t hx711_read_average(int samples, int32_t *avg);

/* Loads the tare offset (RTC → SD → fresh tare). Returns true if a tare was
 * just performed – that cycle's reading is not logged. */
bool      loadcell_prepare(void);
esp_err_t loadcell_read(float *grams, int32_t *raw);
