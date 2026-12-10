// =============================================================================
//  suncalc.h – sunrise / sunset from latitude, longitude and date.
//  Pure C++ (no Arduino dependencies) so it can be unit-tested on a PC.
//  Algorithm: "Almanac for Computers" (US Naval Observatory), official zenith
//  90.833° (accounts for refraction and the solar disc). Accuracy ≈ ±2 min.
// =============================================================================
#ifndef SUNCALC_H
#define SUNCALC_H

enum SunResult {
    SUN_OK          = 0,   // normal day: rise and set both happen
    SUN_ALWAYS_UP   = 1,   // polar day   (sun never sets)
    SUN_ALWAYS_DOWN = 2    // polar night (sun never rises)
};

// Day of year, 1 … 365/366 (leap years handled).
int sun_day_of_year(int year, int month, int day);

// Computes local sunrise and sunset as minutes after local midnight (0 … 1439).
//   lat, lon : degrees (north / east positive)
//   tzHours  : local offset from UTC in hours (e.g. 5.5 for IST)
SunResult sun_compute(int year, int month, int day,
                      double lat, double lon, double tzHours,
                      int* sunriseMin, int* sunsetMin);

#endif // SUNCALC_H
