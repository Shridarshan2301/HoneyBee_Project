#include "audio_utils.h"
#include "audio.h"

void enter_deep_sleep(uint64_t sleep_time_sec) {
    i2s_channel_disable(rx_chan);
    esp_sleep_enable_timer_wakeup(sleep_time_sec * 1000000ULL);
    esp_deep_sleep_start();
}