/*
 * scheduler.h – day/night window from the site's latitude/longitude.
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    int  sunrise_min;       /* today, minutes after local midnight */
    int  sunset_min;
    bool polar_day;
    bool polar_night;
} sun_times_t;

void     scheduler_today(sun_times_t *out);
/* 0 = daytime (run the cycle); otherwise seconds until the next sunrise. */
uint32_t scheduler_night_sleep_s(void);
