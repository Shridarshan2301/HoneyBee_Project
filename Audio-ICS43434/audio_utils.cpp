#include "audio_utils.h"
#include "audio.h"

void wake() {
    Serial.println("[WAKE] System awake from deep sleep.");
}

void enter_deep_sleep(uint64_t sleep_time_sec) {
    Serial.printf("[SLEEP] System entering deep sleep for %llu seconds...\n", sleep_time_sec);

    i2s_channel_disable(rx_chan);

    esp_err_t err = esp_sleep_enable_timer_wakeup(sleep_time_sec * 1000000ULL);
    if (err != ESP_OK) {
        Serial.printf("[SLEEP] Failed to configure wakeup timer! Error: %s\n", esp_err_to_name(err));
        Serial.println("[SLEEP] Forcing restart via watchdog...");
        esp_task_wdt_init(1, true);
        esp_task_wdt_add(NULL);
        while (true);
    }

    esp_deep_sleep_start();
}
