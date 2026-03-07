#ifndef AUDIO_UTILS_H
#define AUDIO_UTILS_H

#include <Arduino.h>
#include "esp_sleep.h"
#include "esp_task_wdt.h"

void wake();
void enter_deep_sleep(uint64_t sleep_time_sec);

#endif
