#include "audio_features.h"
#include <math.h>
#include <string.h>

#define AF_PI          3.14159265358979f
#define FULL_SCALE_24  8388608.0f

const float AF_BAND_EDGES[AF_NUM_BANDS][2] = {
    { 100.0f,  200.0f }, { 200.0f, 300.0f }, { 300.0f, 400.0f },
    { 400.0f,  500.0f }, { 500.0f, 600.0f }, { 600.0f, 1000.0f },
};

void af_begin(af_state_t *st, float sample_rate)
{
    st->fs = sample_rate;
    st->sum_sq = 0.0;
    st->count = 0;
    st->frames = 0;
    st->fill = 0;
    memset(st->power, 0, sizeof(st->power));
    for (int i = 0; i < AF_FFT_SIZE; i++) {
        st->window[i] = 0.5f * (1.0f - cosf(2.0f * AF_PI * i / (AF_FFT_SIZE - 1)));
    }
}

/* In-place iterative radix-2 FFT. */
static void fft(float *re, float *im, int n)
{
    for (int i = 1, j = 0; i < n; i++) {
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

static void analyse_frame(af_state_t *st)
{
    float mean = 0.0f;
    for (int i = 0; i < AF_FFT_SIZE; i++) mean += st->frame[i];
    mean /= AF_FFT_SIZE;

    for (int i = 0; i < AF_FFT_SIZE; i++) {
        st->re[i] = ((st->frame[i] - mean) / FULL_SCALE_24) * st->window[i];
        st->im[i] = 0.0f;
    }
    fft(st->re, st->im, AF_FFT_SIZE);
    for (int k = 0; k < AF_FFT_SIZE / 2; k++) {
        st->power[k] += st->re[k] * st->re[k] + st->im[k] * st->im[k];
    }
    st->frames++;
}

void af_process(af_state_t *st, const int32_t *samples, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        const float s = (float)samples[i];
        st->sum_sq += (double)s * (double)s;
        st->count++;
        st->frame[st->fill++] = s;
        if (st->fill == AF_FFT_SIZE) {
            analyse_frame(st);
            st->fill = 0;
        }
    }
}

void af_finish(af_state_t *st, audio_features_t *out)
{
    memset(out, 0, sizeof(*out));
    out->frames = st->frames;

    if (st->count > 0) {
        const double rms = sqrt(st->sum_sq / (double)st->count) / FULL_SCALE_24;
        out->rms_dbfs = (rms > 1e-7) ? (float)(20.0 * log10(rms)) : -140.0f;
    } else {
        out->rms_dbfs = -140.0f;
    }
    if (st->frames == 0) { out->valid = false; return; }

    const float bin_hz = st->fs / AF_FFT_SIZE;

    float best = -1.0f; int best_k = 0;
    double num = 0.0, den = 0.0;
    double bands[AF_NUM_BANDS] = { 0 };
    double total = 0.0;

    for (int k = 0; k < AF_FFT_SIZE / 2; k++) {
        const float f = k * bin_hz;
        const float p = st->power[k];
        if (f >= 100.0f && f <= 1000.0f && p > best) { best = p; best_k = k; }
        if (f >= 50.0f && f <= 2000.0f) { num += (double)f * p; den += p; }
        for (int b = 0; b < AF_NUM_BANDS; b++) {
            if (f >= AF_BAND_EDGES[b][0] && f < AF_BAND_EDGES[b][1]) {
                bands[b] += p;
                total += p;
                break;
            }
        }
    }
    out->peak_hz = best_k * bin_hz;
    out->centroid_hz = (den > 0.0) ? (float)(num / den) : 0.0f;
    for (int b = 0; b < AF_NUM_BANDS; b++) {
        out->band_frac[b] = (total > 0.0) ? (float)(bands[b] / total) : 0.0f;
    }
    out->valid = true;
}
