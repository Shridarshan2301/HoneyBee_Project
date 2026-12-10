#ifndef SCHEDULER_H
#define SCHEDULER_H

#include <Arduino.h>
#include <RTClib.h>

struct SunTimes {
    uint8_t sunrise_h;
    uint8_t sunrise_m;
    uint8_t sunset_h;
    uint8_t sunset_m;
    uint8_t status;     // SunResult: 0 = normal, 1 = always day, 2 = always night
};

// Sunrise / sunset for a date at SITE_LATITUDE / SITE_LONGITUDE (config.h),
// computed astronomically (see suncalc.h).
SunTimes scheduler_get_for_date(uint16_t year, uint8_t month, uint8_t day);

// True if `now` is between today's sunrise and sunset.
bool scheduler_is_daytime(const DateTime& now);

// Prints today's active (sunrise – sunset) window to Serial.
void scheduler_print_daytime_window();

// Night: set the SD night flag, notify, and deep-sleep until next sunrise.
// Day:   return immediately. Also handles the "woke from night" notification.
// The night-sleep flag lives on SD (/BootCount/night_flag.txt) so it
// survives a full power cut.
void scheduler_check_and_sleep_if_night();

#endif // SCHEDULER_H
