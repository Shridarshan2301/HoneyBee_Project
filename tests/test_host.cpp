// =============================================================================
//  Host-side unit tests for the platform-independent firmware modules.
//  Build & run from the tests/ folder (Linux / macOS / MinGW):
//      g++ -std=c++17 -O2 -I../HiveSense_Firmware test_host.cpp
//          ../HiveSense_Firmware/suncalc.cpp ../HiveSense_Firmware/audio_features.cpp
//          -o test_runner && ./test_runner
// =============================================================================
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <vector>
#include "suncalc.h"
#include "audio_features.h"

static int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do {                                      \
    if (cond) { g_pass++; }                                        \
    else { g_fail++; std::printf("FAIL %s:%d  ", __FILE__, __LINE__); \
           std::printf(__VA_ARGS__); std::printf("\n"); }          \
} while (0)

static bool near(double a, double b, double tol) { return std::fabs(a - b) <= tol; }

// ── suncalc ──────────────────────────────────────────────────────────────────
static void test_day_of_year() {
    CHECK(sun_day_of_year(2026, 1, 1)   == 1,   "Jan 1");
    CHECK(sun_day_of_year(2026, 12, 31) == 365, "Dec 31 non-leap");
    CHECK(sun_day_of_year(2024, 12, 31) == 366, "Dec 31 leap");
    CHECK(sun_day_of_year(2024, 3, 1)   == 61,  "Mar 1 leap");
    CHECK(sun_day_of_year(2100, 3, 1)   == 60,  "2100 is not a leap year");
}

static void test_sun_bengaluru() {
    // Reference values (Bengaluru, IST): Jan 1 ≈ 06:41 / 18:05, Jun 1 ≈ 05:53 / 18:42
    int rise = 0, set = 0;
    CHECK(sun_compute(2026, 1, 1, 12.9716, 77.5946, 5.5, &rise, &set) == SUN_OK, "Jan status");
    CHECK(near(rise, 6 * 60 + 41, 5), "Jan sunrise %02d:%02d", rise / 60, rise % 60);
    CHECK(near(set, 18 * 60 + 5, 5),  "Jan sunset %02d:%02d",  set / 60,  set % 60);

    CHECK(sun_compute(2026, 6, 1, 12.9716, 77.5946, 5.5, &rise, &set) == SUN_OK, "Jun status");
    CHECK(near(rise, 5 * 60 + 53, 5), "Jun sunrise %02d:%02d", rise / 60, rise % 60);
    CHECK(near(set, 18 * 60 + 42, 5), "Jun sunset %02d:%02d",  set / 60,  set % 60);
}

static void test_sun_london() {
    // London summer solstice (BST, UTC+1): ≈ 04:43 / 21:21
    int rise = 0, set = 0;
    CHECK(sun_compute(2026, 6, 21, 51.5074, -0.1278, 1.0, &rise, &set) == SUN_OK, "London status");
    CHECK(near(rise, 4 * 60 + 43, 5), "London sunrise %02d:%02d", rise / 60, rise % 60);
    CHECK(near(set, 21 * 60 + 21, 5), "London sunset %02d:%02d",  set / 60,  set % 60);
}

static void test_sun_polar() {
    int rise = 0, set = 0;
    CHECK(sun_compute(2026, 6, 21, 78.22, 15.65, 2.0, &rise, &set) == SUN_ALWAYS_UP,
          "Svalbard midnight sun");
    CHECK(sun_compute(2026, 12, 21, 78.22, 15.65, 1.0, &rise, &set) == SUN_ALWAYS_DOWN,
          "Svalbard polar night");
}

// ── audio_features ───────────────────────────────────────────────────────────
static AudioFeatureExtractor g_ex;   // large – keep off the stack

static AudioFeatures analyse(const std::vector<int32_t>& s) {
    AudioFeatures f;
    g_ex.begin(16000.0f);
    // Feed in uneven chunks to exercise frame buffering
    size_t i = 0, chunk = 300;
    while (i < s.size()) {
        size_t n = (s.size() - i < chunk) ? s.size() - i : chunk;
        g_ex.process(&s[i], n);
        i += n;
    }
    g_ex.finish(f);
    return f;
}

static std::vector<int32_t> tone(double hz, double ampFrac, double seconds) {
    const double PI = 3.14159265358979323846;
    const double fs = 16000.0, fsMax = 8388607.0;
    std::vector<int32_t> v((size_t)(fs * seconds));
    for (size_t n = 0; n < v.size(); n++)
        v[n] = (int32_t)(ampFrac * fsMax * std::sin(2.0 * PI * hz * n / fs));
    return v;
}

static void test_audio_tone() {
    AudioFeatures f = analyse(tone(440.0, 0.5, 2.0));
    CHECK(f.valid, "valid");
    CHECK(f.frames == 62, "frames = %u", (unsigned)f.frames);       // 32000 / 512
    CHECK(near(f.rms_dbfs, -9.03, 0.2), "rms %.2f dBFS", f.rms_dbfs);  // 0.5/√2
    CHECK(near(f.peak_hz, 440.0, 31.25), "peak %.1f Hz", f.peak_hz);
    CHECK(near(f.centroid_hz, 440.0, 40.0), "centroid %.1f Hz", f.centroid_hz);
    CHECK(f.band_frac[3] > 0.9f, "400-500 Hz band %.3f", f.band_frac[3]);

    float sum = 0;
    for (int b = 0; b < AF_NUM_BANDS; b++) sum += f.band_frac[b];
    CHECK(near(sum, 1.0, 1e-3), "bands sum %.4f", sum);
}

static void test_audio_hum() {
    // Typical colony hum ~250 Hz
    AudioFeatures f = analyse(tone(250.0, 0.1, 1.0));
    CHECK(near(f.peak_hz, 250.0, 31.25), "peak %.1f Hz", f.peak_hz);
    CHECK(f.band_frac[1] > 0.8f, "200-300 Hz band %.3f", f.band_frac[1]);
}

static void test_audio_silence_and_short() {
    AudioFeatures f = analyse(std::vector<int32_t>(4096, 0));
    CHECK(f.rms_dbfs <= -139.0f, "silence rms %.1f", f.rms_dbfs);

    AudioFeatures g = analyse(std::vector<int32_t>(100, 1000));   // < 1 frame
    CHECK(!g.valid, "short clip has no spectral frame");
    CHECK(g.frames == 0, "frames %u", (unsigned)g.frames);
}

int main() {
    test_day_of_year();
    test_sun_bengaluru();
    test_sun_london();
    test_sun_polar();
    test_audio_tone();
    test_audio_hum();
    test_audio_silence_and_short();

    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
