/*
 * power.h – peripheral power rail (MOSFET) and deep sleep.
 * The rail pin is latched LOW with GPIO hold during deep sleep, so the
 * sensors draw no current and the gate cannot float between cycles.
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>

void power_rail_on(void);
void power_rail_off(void);          /* drive LOW and hold through deep sleep */

/* Stops the watchdog, cuts the rail and enters deep sleep. Never returns. */
void power_deep_sleep(uint32_t seconds) __attribute__((noreturn));

/* True if this boot is a timer wake from deep sleep (not power-on/reset). */
bool power_woke_from_sleep(void);
