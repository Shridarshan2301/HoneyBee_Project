/*
 * suncalc.h – sunrise / sunset from latitude, longitude and date.
 * Pure C, no ESP-IDF dependencies (unit-tested on the host).
 * Algorithm: "Almanac for Computers" (US Naval Observatory), zenith 90.833°.
 * Accuracy ≈ ±2 minutes.
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SUN_OK          = 0,   /* normal day                 */
    SUN_ALWAYS_UP   = 1,   /* polar day: sun never sets  */
    SUN_ALWAYS_DOWN = 2,   /* polar night: never rises   */
} sun_result_t;

/* Day of year 1…365/366 (leap years handled). */
int sun_day_of_year(int year, int month, int day);

/* Local sunrise / sunset in minutes after local midnight (0…1439).
 * lat/lon in degrees (N/E positive), tz_hours = local offset from UTC. */
sun_result_t sun_compute(int year, int month, int day,
                         double lat, double lon, double tz_hours,
                         int *sunrise_min, int *sunset_min);

#ifdef __cplusplus
}
#endif
