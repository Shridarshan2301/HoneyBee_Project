/*
 * wdt.h – task watchdog around the whole wake cycle, plus reset diagnostics.
 * If any step hangs (I2S, Wi-Fi, TLS, SD) the chip resets instead of
 * draining the battery while stuck awake.
 */
#pragma once

#include <stdbool.h>

void wdt_begin(void);
void wdt_feed(void);
void wdt_end(void);

const char *wdt_reset_reason_str(void);
bool wdt_reset_was_abnormal(void);   /* panic, watchdog or brown-out */
