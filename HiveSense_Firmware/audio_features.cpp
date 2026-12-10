#include "audio_features.h"
#include <math.h>
#include <string.h>

static const float AF_PI = 3.14159265358979f;
static const float FULL_SCALE_24 = 8388608.0f;   // 2^23

const float AF_BAND_EDGES[AF_NUM_BANDS][2] = {
    { 100.0f,  200.0f },
    { 200.0f,  300.0f },
    { 300.0f,  400.0f },
    { 400.0f,  500.0f },
    { 500.0f,  600.0f },
    { 600.0f, 1000.0f },
};

void AudioFeatureExtractor::begin(float sampleRate) {
    _fs     = sampleRate;
    _sumSq  = 0.0;
    _count  = 0;
    _frames = 0;
    _fill   = 0;
    memset(_power, 0, sizeof(_power));
    for (int i = 0; i < AF_FFT_SIZE; i++) {
        _window[i] = 0.5f * (1.0f - cosf(2.0f * AF_PI * i / (AF_FFT_SIZE - 1)));  // Hann
    }
}

void AudioFeatureExtractor::process(const int32_t* samples, size_t n) {
    for (size_t i = 0; i < n; i++) {
        const float s = (float)samples[i];
        _sumSq += (double)s * (double)s;
        _count++;

        _frame[_fill++] = s;
        if (_fill == AF_FFT_SIZE) {
            analyseFrame();
            _fill = 0;
        }
    }
}

void AudioFeatureExtractor::analyseFrame() {
    float mean = 0.0f;
    for (int i = 0; i < AF_FFT_SIZE; i++) mean += _frame[i];
    mean /= AF_FFT_SIZE;

    for (int i = 0; i < AF_FFT_SIZE; i++) {
        _re[i] = ((_frame[i] - mean) / FULL_SCALE_24) * _window[i];
        _im[i] = 0.0f;
    }
    fft(_re, _im, AF_FFT_SIZE);
    for (int k = 0; k < AF_FFT_SIZE / 2; k++) {
        _power[k] += _re[k] * _re[k] + _im[k] * _im[k];
    }
    _frames++;
}

// In-place iterative radix-2 Cooley–Tukey FFT (n must be a power of two).
void AudioFeatureExtractor::fft(float* re, float* im, int n) {
    for (int i = 1, j = 0; i < n; i++) {                 // bit-reversal permutation
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) {
            float t = re[i]; re[i] = re[j]; re[j] = t;
            t = im[i]; im[i] = im[j]; im[j] = t;
        }
    }
    for (int len = 2; len <= n; len <<= 1) {
        const float ang = -2.0f * AF_PI / len;
        const float wr = cosf(ang), wi = sinf(ang);
        for (int i = 0; i < n; i += len) {
            float cr = 1.0f, ci = 0.0f;
            for (int k = 0; k < len / 2; k++) {
                const int a = i + k, b = i + k + len / 2;
                const float tr = re[b] * cr - im[b] * ci;
                const float ti = re[b] * ci + im[b] * cr;
                re[b] = re[a] - tr;  im[b] = im[a] - ti;
                re[a] += tr;         im[a] += ti;
                const float ncr = cr * wr - ci * wi;
                ci = cr * wi + ci * wr;
                cr = ncr;
            }
        }
    }
}

void AudioFeatureExtractor::finish(AudioFeatures& out) {
    memset(&out, 0, sizeof(out));
    out.frames = _frames;

    if (_count > 0) {
        const double rms = sqrt(_sumSq / (double)_count) / FULL_SCALE_24;
        out.rms_dbfs = (rms > 1e-7) ? (float)(20.0 * log10(rms)) : -140.0f;
    } else {
        out.rms_dbfs = -140.0f;
    }

    if (_frames == 0) { out.valid = false; return; }

    const float binHz = _fs / AF_FFT_SIZE;

    // Peak in the bee band (100–1000 Hz)
    float best = -1.0f; int bestK = 0;
    for (int k = 0; k < AF_FFT_SIZE / 2; k++) {
        const float f = k * binHz;
        if (f >= 100.0f && f <= 1000.0f && _power[k] > best) { best = _power[k]; bestK = k; }
    }
    out.peak_hz = bestK * binHz;

    // Spectral centroid (50–2000 Hz)
    double num = 0.0, den = 0.0;
    for (int k = 0; k < AF_FFT_SIZE / 2; k++) {
        const float f = k * binHz;
        if (f >= 50.0f && f <= 2000.0f) { num += (double)f * _power[k]; den += _power[k]; }
    }
    out.centroid_hz = (den > 0.0) ? (float)(num / den) : 0.0f;

    // Relative band energies
    double bands[AF_NUM_BANDS] = { 0 };
    double total = 0.0;
    for (int k = 0; k < AF_FFT_SIZE / 2; k++) {
        const float f = k * binHz;
        for (int b = 0; b < AF_NUM_BANDS; b++) {
            if (f >= AF_BAND_EDGES[b][0] && f < AF_BAND_EDGES[b][1]) {
                bands[b] += _power[k];
                total    += _power[k];
                break;
            }
        }
    }
    for (int b = 0; b < AF_NUM_BANDS; b++) {
        out.band_frac[b] = (total > 0.0) ? (float)(bands[b] / total) : 0.0f;
    }
    out.valid = true;
}
