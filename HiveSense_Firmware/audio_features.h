// =============================================================================
//  audio_features.h – on-device acoustic feature extraction for hive audio.
//  Pure C++ (no Arduino dependencies) so it can be unit-tested on a PC.
//
//  Computed per recording (streaming, ~7 KB RAM):
//    • RMS level in dBFS (24-bit full scale)
//    • Peak frequency in the 100–1000 Hz bee band
//    • Spectral centroid (50–2000 Hz)
//    • Relative energy in six bands (sum = 1) commonly used in hive acoustics:
//        100–200, 200–300, 300–400, 400–500, 500–600, 600–1000 Hz
//      (colony "hum" sits around 200–300 Hz; queen piping / pre-swarm activity
//       shifts energy into the 400–600 Hz region).
//  Method: 512-point FFT, Hann window, DC removed, power averaged over frames
//  (Welch-style, non-overlapping).
// =============================================================================
#ifndef AUDIO_FEATURES_H
#define AUDIO_FEATURES_H

#include <stdint.h>
#include <stddef.h>

#define AF_FFT_SIZE   512
#define AF_NUM_BANDS  6

struct AudioFeatures {
    float    rms_dbfs;                 // -inf … 0 dBFS (clamped at -140)
    float    peak_hz;                  // dominant frequency 100–1000 Hz
    float    centroid_hz;              // spectral centroid 50–2000 Hz
    float    band_frac[AF_NUM_BANDS];  // relative band energy, sums to 1
    uint32_t frames;                   // number of FFT frames analysed
    bool     valid;                    // false if no full frame was processed
};

// Lower / upper edges of each band in Hz.
extern const float AF_BAND_EDGES[AF_NUM_BANDS][2];

class AudioFeatureExtractor {
public:
    // sampleRate in Hz. Must be called before process().
    void begin(float sampleRate);

    // Feed signed 24-bit samples (held in int32_t). RMS uses every sample;
    // spectral analysis runs on each complete block of AF_FFT_SIZE samples.
    void process(const int32_t* samples, size_t n);

    // Produces the final features. Can be called once per begin().
    void finish(AudioFeatures& out);

private:
    void analyseFrame();
    static void fft(float* re, float* im, int n);

    float    _fs = 16000.0f;
    double   _sumSq = 0.0;
    uint64_t _count = 0;
    uint32_t _frames = 0;
    size_t   _fill = 0;

    float _frame[AF_FFT_SIZE];
    float _re[AF_FFT_SIZE];
    float _im[AF_FFT_SIZE];
    float _window[AF_FFT_SIZE];
    float _power[AF_FFT_SIZE / 2];
};

#endif // AUDIO_FEATURES_H
