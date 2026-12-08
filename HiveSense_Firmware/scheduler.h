#ifndef SCHEDULER_H
#define SCHEDULER_H

#include <Arduino.h>
#include <RTClib.h>

struct SunTimes {
    uint8_t sunrise_h;
    uint8_t sunrise_m;
    uint8_t sunset_h;
    uint8_t sunset_m;
};

// NOTE: the night-sleep flag is persisted on the SD card
// (/BootCount/night_flag.txt) – see readNightSleepFlag()/writeNightSleepFlag().

// Returns interpolated sunrise/sunset for a specific date
SunTimes scheduler_get_for_date(uint8_t month, uint8_t day);

// Returns raw table entry for a given month (no interpolation)
SunTimes scheduler_get(uint8_t month);

// Prints today's active (sunrise – sunset) window to Serial.
void scheduler_print_daytime_window();

// If night: set flag, sleep until next sunrise. If day: return immediately.
void scheduler_check_and_sleep_if_night();

#endif // SCHEDULER_H