#include "suncalc.h"
#include <math.h>

static const double SUN_PI     = 3.14159265358979323846;
static const double DEG2RAD    = SUN_PI / 180.0;
static const double RAD2DEG    = 180.0 / SUN_PI;
static const double ZENITH_DEG = 90.833;

static double wrap(double v, double range) {
    v = fmod(v, range);
    return (v < 0) ? v + range : v;
}

static bool isLeap(int y) {
    return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

int sun_day_of_year(int year, int month, int day) {
    static const int cum[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    if (month < 1)  month = 1;
    if (month > 12) month = 12;
    int n = cum[month - 1] + day;
    if (month > 2 && isLeap(year)) n += 1;
    return n;
}

// Returns local time in fractional hours, or a negative code on polar cases:
//   -1 = sun never rises, -2 = sun never sets.
static double sunEvent(int doy, double lat, double lon, double tzHours, bool rising) {
    const double lngHour = lon / 15.0;
    const double t = doy + (((rising ? 6.0 : 18.0) - lngHour) / 24.0);

    const double M = (0.9856 * t) - 3.289;                         // mean anomaly
    double L = M + 1.916 * sin(M * DEG2RAD) + 0.020 * sin(2 * M * DEG2RAD) + 282.634;
    L = wrap(L, 360.0);                                             // true longitude

    double RA = RAD2DEG * atan(0.91764 * tan(L * DEG2RAD));        // right ascension
    RA = wrap(RA, 360.0);
    RA += floor(L / 90.0) * 90.0 - floor(RA / 90.0) * 90.0;        // same quadrant as L
    RA /= 15.0;

    const double sinDec = 0.39782 * sin(L * DEG2RAD);
    const double cosDec = cos(asin(sinDec));

    const double cosH = (cos(ZENITH_DEG * DEG2RAD) - sinDec * sin(lat * DEG2RAD))
                      / (cosDec * cos(lat * DEG2RAD));
    if (cosH >  1.0) return -1.0;   // never rises
    if (cosH < -1.0) return -2.0;   // never sets

    double H = rising ? 360.0 - RAD2DEG * acos(cosH) : RAD2DEG * acos(cosH);
    H /= 15.0;

    const double T  = H + RA - (0.06571 * t) - 6.622;               // local mean time
    const double UT = wrap(T - lngHour, 24.0);
    return wrap(UT + tzHours, 24.0);
}

SunResult sun_compute(int year, int month, int day,
                      double lat, double lon, double tzHours,
                      int* sunriseMin, int* sunsetMin) {
    const int doy = sun_day_of_year(year, month, day);
    const double rise = sunEvent(doy, lat, lon, tzHours, true);
    const double set  = sunEvent(doy, lat, lon, tzHours, false);

    if (rise == -1.0 || set == -1.0) return SUN_ALWAYS_DOWN;
    if (rise == -2.0 || set == -2.0) return SUN_ALWAYS_UP;

    if (sunriseMin) *sunriseMin = (int)(rise * 60.0 + 0.5) % 1440;
    if (sunsetMin)  *sunsetMin  = (int)(set  * 60.0 + 0.5) % 1440;
    return SUN_OK;
}
