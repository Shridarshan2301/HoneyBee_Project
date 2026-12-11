/*
 * audio_features.h – streaming acoustic feature extraction for hive audio.
 * Pure C, no ESP-IDF dependencies (unit-tested on the host).
 *
 * Per clip: RMS (dBFS, 24-bit full scale), peak frequency 100–1000 Hz,
 * spectral centroid 50–2000 Hz and relative energy in six bands:
 *   100–200, 200–300, 300–400, 400–500, 500–600, 600–1000 Hz.
 * Method: DC removal, Hann window, 512-point FFT, power averaged over frames.
 */
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AF_FFT_SIZE   512
#define AF_NUM_BANDS  6

typedef struct {
    float    rms_dbfs;
    float    peak_hz;
    float    centroid_hz;
    float    band_frac[AF_NUM_BANDS];
    uint32_t frames;
    bool     valid;          /* false if no complete FFT frame was analysed */
} audio_features_t;

extern const float AF_BAND_EDGES[AF_NUM_BANDS][2];

/* Working state (~9 KB) – allocate statically, not on a task stack. */
typedef struct {
    float    fs;
    double   sum_sq;
    uint64_t count;
    uint32_t frames;
    size_t   fill;
    float    frame[AF_FFT_SIZE];
    float    re[AF_FFT_SIZE];
    float    im[AF_FFT_SIZE];
    float    window[AF_FFT_SIZE];
    float    power[AF_FFT_SIZE / 2];
} af_state_t;

void af_begin(af_state_t *st, float sample_rate);
void af_process(af_state_t *st, const int32_t *samples, size_t n);   /* signed 24-bit */
void af_finish(af_state_t *st, audio_features_t *out);

#ifdef __cplusplus
}
#endif
