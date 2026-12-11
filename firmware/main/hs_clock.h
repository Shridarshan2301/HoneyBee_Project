/*
 * hs_clock.h – choosing a trustworthy time source.
 *
 *   1. DS3231 – valid date AND oscillator-stop flag clear
 *   2. ESP32 internal RTC – keeps running through deep sleep
 *   3. NTP over Wi-Fi
 *   4. none → caller sleeps and retries (no undated records are written)
 *
 * The DS3231 stores UTC; local time comes from CONFIG_HS_TZ.
 */
#pragma once

#include <stdbool.h>

typedef enum {
    CLOCK_NONE = 0,
    CLOCK_DS3231,
    CLOCK_INTERNAL,
    CLOCK_NTP,
} clock_source_t;

/* Sets TZ, picks a time source and sets the system clock.
 * cold_boot: power-on / reset (not a deep-sleep wake) → also try NTP once. */
clock_source_t clock_init(bool cold_boot);

/* NTP sync while Wi-Fi is up; writes the DS3231 on success. */
bool clock_sync_ntp(void);

bool clock_rtc_present(void);
const char *clock_source_str(clock_source_t s);
