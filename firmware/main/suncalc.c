#include "suncalc.h"
#include <math.h>

#define SUN_PI      3.14159265358979323846
#define DEG2RAD     (SUN_PI / 180.0)
#define RAD2DEG     (180.0 / SUN_PI)
#define ZENITH_DEG  90.833

static double wrap(double v, double range)
{
    v = fmod(v, range);
    return (v < 0) ? v + range : v;
}

static int is_leap(int y)
{
    return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

int sun_day_of_year(int year, int month, int day)
{
    static const int cum[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    if (month < 1)  month = 1;
    if (month > 12) month = 12;
    int n = cum[month - 1] + day;
    if (month > 2 && is_leap(year)) n += 1;
    return n;
}

/* Local time in fractional hours; -1 = never rises, -2 = never sets. */
static double sun_event(int doy, double lat, double lon, double tz_hours, int rising)
{
    const double lng_hour = lon / 15.0;
    const double t = doy + (((rising ? 6.0 : 18.0) - lng_hour) / 24.0);

    const double M = (0.9856 * t) - 3.289;
    double L = M + 1.916 * sin(M * DEG2RAD) + 0.020 * sin(2 * M * DEG2RAD) + 282.634;
    L = wrap(L, 360.0);

    double RA = RAD2DEG * atan(0.91764 * tan(L * DEG2RAD));
    RA = wrap(RA, 360.0);
    RA += floor(L / 90.0) * 90.0 - floor(RA / 90.0) * 90.0;
    RA /= 15.0;

    const double sin_dec = 0.39782 * sin(L * DEG2RAD);
    const double cos_dec = cos(asin(sin_dec));
    const double cos_h = (cos(ZENITH_DEG * DEG2RAD) - sin_dec * sin(lat * DEG2RAD))
                       / (cos_dec * cos(lat * DEG2RAD));
    if (cos_h >  1.0) return -1.0;
    if (cos_h < -1.0) return -2.0;

    double H = rising ? 360.0 - RAD2DEG * acos(cos_h) : RAD2DEG * acos(cos_h);
    H /= 15.0;

    const double T  = H + RA - (0.06571 * t) - 6.622;
    const double UT = wrap(T - lng_hour, 24.0);
    return wrap(UT + tz_hours, 24.0);
}

sun_result_t sun_compute(int year, int month, int day,
                         double lat, double lon, double tz_hours,
                         int *sunrise_min, int *sunset_min)
{
    const int doy = sun_day_of_year(year, month, day);
    const double rise = sun_event(doy, lat, lon, tz_hours, 1);
    const double set  = sun_event(doy, lat, lon, tz_hours, 0);

    if (rise == -1.0 || set == -1.0) return SUN_ALWAYS_DOWN;
    if (rise == -2.0 || set == -2.0) return SUN_ALWAYS_UP;

    if (sunrise_min) *sunrise_min = (int)(rise * 60.0 + 0.5) % 1440;
    if (sunset_min)  *sunset_min  = (int)(set  * 60.0 + 0.5) % 1440;
    return SUN_OK;
}
