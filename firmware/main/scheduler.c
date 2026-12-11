#include "scheduler.h"
#include "suncalc.h"
#include "logic.h"
#include "hs_config.h"

#include <time.h>
#include "esp_log.h"

static const char *TAG = "sched";

/* Current UTC offset in hours, derived from the TZ rules (handles DST). */
static double utc_offset_hours(time_t now)
{
    struct tm lt, gt;
    localtime_r(&now, &lt);
    gmtime_r(&now, &gt);
    long diff = (lt.tm_hour - gt.tm_hour) * 3600L + (lt.tm_min - gt.tm_min) * 60L;
    if (lt.tm_yday != gt.tm_yday) {
        /* crosses midnight: one day forward or back (handles year wrap) */
        const bool ahead = (lt.tm_year > gt.tm_year) ||
                           (lt.tm_year == gt.tm_year && lt.tm_yday > gt.tm_yday);
        diff += ahead ? 86400L : -86400L;
    }
    return diff / 3600.0;
}

static sun_result_t sun_for(const struct tm *t, double tz, int *rise, int *set)
{
    return sun_compute(t->tm_year + 1900, t->tm_mon + 1, t->tm_mday,
                       hs_latitude(), hs_longitude(), tz, rise, set);
}

void scheduler_today(sun_times_t *out)
{
    const time_t now = time(NULL);
    struct tm t;
    localtime_r(&now, &t);
    const sun_result_t r = sun_for(&t, utc_offset_hours(now), &out->sunrise_min, &out->sunset_min);
    out->polar_day   = (r == SUN_ALWAYS_UP);
    out->polar_night = (r == SUN_ALWAYS_DOWN);
    if (r != SUN_OK) { out->sunrise_min = 0; out->sunset_min = 1440; }
}

uint32_t scheduler_night_sleep_s(void)
{
    const time_t now = time(NULL);
    const double tz = utc_offset_hours(now);
    struct tm t;
    localtime_r(&now, &t);

    sun_times_t today;
    scheduler_today(&today);
    if (today.polar_day)   return 0;
    if (today.polar_night) return 6 * 3600;           /* re-check every 6 h */

    const time_t tomorrow_t = now + 86400;
    struct tm tm2;
    localtime_r(&tomorrow_t, &tm2);
    int rise2 = today.sunrise_min, set2;
    if (sun_for(&tm2, tz, &rise2, &set2) != SUN_OK) rise2 = today.sunrise_min;

    const int32_t now_s = t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec;
    const uint32_t wait = logic_night_sleep_s(now_s, today.sunrise_min, today.sunset_min, rise2);
    ESP_LOGI(TAG, "sunrise %02d:%02d sunset %02d:%02d -> %s",
             today.sunrise_min / 60, today.sunrise_min % 60,
             today.sunset_min / 60, today.sunset_min % 60, wait ? "night" : "day");
    return wait;
}
