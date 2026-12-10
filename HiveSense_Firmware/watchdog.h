// =============================================================================
//  watchdog.h – hardware task watchdog + reset-reason reporting.
//  If any wake cycle hangs (I²S, Wi-Fi, SMTP, SD…) for longer than
//  WDT_TIMEOUT_SEC without a feed, the ESP32 resets and the next boot logs it.
// =============================================================================
#ifndef WATCHDOG_H
#define WATCHDOG_H

#include "config.h"

void        wdt_begin();     // configure + subscribe the setup() task
void        wdt_feed();      // call inside long-running loops
void        wdt_end();       // unsubscribe before deep sleep

const char* resetReasonStr();   // human-readable esp_reset_reason()
bool        resetWasAbnormal(); // watchdog / panic / brown-out

#endif // WATCHDOG_H
