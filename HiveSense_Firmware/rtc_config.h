#ifndef RTC_CONFIG_H
#define RTC_CONFIG_H

#include "config.h"

bool  initRTC();

// Formats the current RTC time as "YYYY-MM-DD HH:MM:SS" (buffer ≥ 20 bytes).
char* Time_(char* buffer);

// Syncs the DS3231 from NTP. Wi-Fi must already be connected.
bool  clock_Synchronization();

// True if the RTC holds an invalid / unset time.
bool  rtc_needsSync();

// Connects to Wi-Fi and syncs the DS3231 via NTP only if the RTC time is invalid.
bool  rtc_syncIfNeeded();

// Timer-based deep sleep for the given number of seconds.
void  goToSleep(uint32_t sleep_duration);

// Recoverable fault: power down peripherals and sleep with exponential back-off
// (RETRY_BASE_SEC × 2^n, capped at RETRY_MAX_SEC). Never returns.
void  retrySleep(const char* reason);

// Resets the back-off counter after a healthy cycle.
void  faultsClear();

// Battery below cutoff: power down and re-check after LOW_BATT_RECHECK_SEC.
void  lowBatterySleep();

#endif
