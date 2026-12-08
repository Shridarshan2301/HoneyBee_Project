#ifndef RTC_CONFIG_H
#define RTC_CONFIG_H
 
#include "config.h"

bool  initRTC();
 
char* Time_(char* buffer);
 
bool  clock_Synchronization();
 
bool  rtc_needsSync();

// Connects to WiFi and syncs the DS3231 via NTP only if the RTC time is invalid.
bool  rtc_syncIfNeeded();

// Timer-based deep sleep for the given number of seconds.
void  goToSleep(uint32_t sleep_duration);

// Deep sleep with no wake source (used on fatal errors / critical battery).
void  foreverSleep();
 
#endif 