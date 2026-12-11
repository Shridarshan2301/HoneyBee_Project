/*
 * i2c_bus.h – shared I²C master bus (SHT45 0x44, MAX17043 0x36, DS3231 0x68).
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

esp_err_t i2c_bus_init(void);
void      i2c_bus_deinit(void);

bool      i2c_bus_probe(uint8_t addr);   /* device answers its address */

esp_err_t i2c_bus_write(uint8_t addr, const uint8_t *data, size_t len);
esp_err_t i2c_bus_read(uint8_t addr, uint8_t *data, size_t len);
esp_err_t i2c_bus_write_read(uint8_t addr, const uint8_t *wr, size_t wlen,
                             uint8_t *rd, size_t rlen);
