/*
 * mic.h – ICS43434 I²S microphone (16 kHz, 24-bit, mono) and WAV recorder.
 */
#pragma once

#include <stdbool.h>
#include "esp_err.h"
#include "audio_features.h"

/* Records CONFIG_HS_AUDIO_SECONDS of audio into a 24-bit mono WAV at `path`.
 * If `features` is non-NULL, acoustic features are computed on the fly.
 * Returns ESP_ERR_NOT_FOUND if the microphone delivers no data. */
esp_err_t mic_record_wav(const char *path, audio_features_t *features);
