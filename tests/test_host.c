/*
 * Host-side unit tests for the platform-independent firmware modules
 * (suncalc.c, audio_features.c, logic.c). No ESP-IDF needed.
 *
 *   Linux / macOS / MinGW:
 *     gcc -std=c11 -O2 -I../firmware/main test_host.c ../firmware/main/suncalc.c \
 *         ../firmware/main/audio_features.c ../firmware/main/logic.c -lm -o test_runner
 *     ./test_runner
 *   Windows (MSVC Developer prompt):
 *     cl /nologo /O2 /I..\firmware\main test_host.c ..\firmware\main\suncalc.c ^
 *        ..\firmware\main\audio_features.c ..\firmware\main\logic.c /Fe:test_runner.exe
 */
#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include "suncalc.h"
#include "audio_features.h"
#include "logic.h"

static int g_fail, g_pass;

#define CHECK(cond, ...) do {                                         \
    if (cond) { g_pass++; }                                           \
    else { g_fail++; printf("FAIL %s:%d  ", __FILE__, __LINE__);      \
           printf(__VA_ARGS__); printf("\n"); }                       \
} while (0)

static int near(double a, double b, double tol) { return fabs(a - b) <= tol; }

/* ── suncalc ───────────────────────────────────────────────────────────── */
static void test_day_of_year(void)
{
    CHECK(sun_day_of_year(2026, 1, 1)   == 1,   "Jan 1");
    CHECK(sun_day_of_year(2026, 12, 31) == 365, "Dec 31 non-leap");
    CHECK(sun_day_of_year(2024, 12, 31) == 366, "Dec 31 leap");
    CHECK(sun_day_of_year(2024, 3, 1)   == 61,  "Mar 1 leap");
    CHECK(sun_day_of_year(2100, 3, 1)   == 60,  "2100 is not a leap year");
}

static void test_sun_bengaluru(void)
{
    /* Reference (Bengaluru, IST): Jan 1 ≈ 06:41 / 18:05, Jun 1 ≈ 05:53 / 18:42 */
    int rise = 0, set = 0;
    CHECK(sun_compute(2026, 1, 1, 12.9716, 77.5946, 5.5, &rise, &set) == SUN_OK, "Jan status");
    CHECK(near(rise, 6 * 60 + 41, 5), "Jan sunrise %02d:%02d", rise / 60, rise % 60);
    CHECK(near(set, 18 * 60 + 5, 5),  "Jan sunset %02d:%02d",  set / 60,  set % 60);

    CHECK(sun_compute(2026, 6, 1, 12.9716, 77.5946, 5.5, &rise, &set) == SUN_OK, "Jun status");
    CHECK(near(rise, 5 * 60 + 53, 5), "Jun sunrise %02d:%02d", rise / 60, rise % 60);
    CHECK(near(set, 18 * 60 + 42, 5), "Jun sunset %02d:%02d",  set / 60,  set % 60);
}

static void test_sun_london(void)
{
    /* London summer solstice (BST, UTC+1): ≈ 04:43 / 21:21 */
    int rise = 0, set = 0;
    CHECK(sun_compute(2026, 6, 21, 51.5074, -0.1278, 1.0, &rise, &set) == SUN_OK, "London status");
    CHECK(near(rise, 4 * 60 + 43, 5), "London sunrise %02d:%02d", rise / 60, rise % 60);
    CHECK(near(set, 21 * 60 + 21, 5), "London sunset %02d:%02d",  set / 60,  set % 60);
}

static void test_sun_polar(void)
{
    int rise = 0, set = 0;
    CHECK(sun_compute(2026, 6, 21, 78.22, 15.65, 2.0, &rise, &set) == SUN_ALWAYS_UP,
          "Svalbard midnight sun");
    CHECK(sun_compute(2026, 12, 21, 78.22, 15.65, 1.0, &rise, &set) == SUN_ALWAYS_DOWN,
          "Svalbard polar night");
}

/* ── audio_features ────────────────────────────────────────────────────── */
static af_state_t g_af;                         /* large – keep off the stack */

static audio_features_t analyse(const int32_t *s, size_t count)
{
    audio_features_t f;
    af_begin(&g_af, 16000.0f);
    for (size_t i = 0; i < count; i += 300) {   /* uneven chunks: frame buffering */
        const size_t n = (count - i < 300) ? count - i : 300;
        af_process(&g_af, s + i, n);
    }
    af_finish(&g_af, &f);
    return f;
}

static int32_t *tone(double hz, double amp, double seconds, size_t *count)
{
    const double PI = 3.14159265358979323846, fs = 16000.0;
    *count = (size_t)(fs * seconds);
    int32_t *v = malloc(*count * sizeof(int32_t));
    for (size_t n = 0; n < *count; n++) v[n] = (int32_t)(amp * 8388607.0 * sin(2.0 * PI * hz * n / fs));
    return v;
}

static void test_audio_tone(void)
{
    size_t n;
    int32_t *s = tone(440.0, 0.5, 2.0, &n);
    audio_features_t f = analyse(s, n);
    free(s);
    CHECK(f.valid, "valid");
    CHECK(f.frames == 62, "frames = %u", (unsigned)f.frames);           /* 32000 / 512 */
    CHECK(near(f.rms_dbfs, -9.03, 0.2), "rms %.2f dBFS", f.rms_dbfs);   /* 0.5/√2 */
    CHECK(near(f.peak_hz, 440.0, 31.25), "peak %.1f Hz", f.peak_hz);
    CHECK(near(f.centroid_hz, 440.0, 40.0), "centroid %.1f Hz", f.centroid_hz);
    CHECK(f.band_frac[3] > 0.9f, "400-500 Hz band %.3f", f.band_frac[3]);
    float sum = 0;
    for (int b = 0; b < AF_NUM_BANDS; b++) sum += f.band_frac[b];
    CHECK(near(sum, 1.0, 1e-3), "bands sum %.4f", sum);
}

static void test_audio_hum(void)
{
    size_t n;
    int32_t *s = tone(250.0, 0.1, 1.0, &n);              /* typical colony hum */
    audio_features_t f = analyse(s, n);
    free(s);
    CHECK(near(f.peak_hz, 250.0, 31.25), "peak %.1f Hz", f.peak_hz);
    CHECK(f.band_frac[1] > 0.8f, "200-300 Hz band %.3f", f.band_frac[1]);
}

static void test_audio_silence_and_short(void)
{
    static int32_t zeros[4096], small[100];
    audio_features_t f = analyse(zeros, 4096);
    CHECK(f.rms_dbfs <= -139.0f, "silence rms %.1f", f.rms_dbfs);

    for (int i = 0; i < 100; i++) small[i] = 1000;
    audio_features_t g = analyse(small, 100);           /* < 1 frame */
    CHECK(!g.valid, "short clip has no spectral frame");
    CHECK(g.frames == 0, "frames %u", (unsigned)g.frames);
}

/* ── logic ─────────────────────────────────────────────────────────────── */
static void test_night_window(void)
{
    const int rise = 6 * 60, set = 18 * 60, rise2 = 6 * 60 + 1;
    CHECK(logic_night_sleep_s(12 * 3600, rise, set, rise2) == 0, "noon is day");
    CHECK(logic_night_sleep_s(5 * 3600, rise, set, rise2) == 3600, "05:00 → 1 h to sunrise");
    CHECK(logic_night_sleep_s(20 * 3600, rise, set, rise2) == 10 * 3600 + 60,
          "20:00 → tomorrow's sunrise (%u)", (unsigned)logic_night_sleep_s(20 * 3600, rise, set, rise2));
    CHECK(logic_night_sleep_s(rise * 60 - 10, rise, set, rise2) == 60, "minimum 60 s");
    CHECK(logic_night_sleep_s(set * 60, rise, set, rise2) > 0, "sunset itself is night");
}

static void test_backoff(void)
{
    CHECK(logic_backoff_s(0, 120, 3600) == 120,  "first retry");
    CHECK(logic_backoff_s(1, 120, 3600) == 240,  "second retry");
    CHECK(logic_backoff_s(4, 120, 3600) == 1920, "fifth retry");
    CHECK(logic_backoff_s(5, 120, 3600) == 3600, "capped");
    CHECK(logic_backoff_s(1000, 120, 3600) == 3600, "no overflow");
}

static void test_battery_latch(void)
{
    CHECK(!logic_battery_latch(false, 3700, 3600, 3700), "healthy");
    CHECK( logic_battery_latch(false, 3600, 3600, 3700), "latch at cut-off");
    CHECK( logic_battery_latch(true,  3650, 3600, 3700), "stay latched inside hysteresis");
    CHECK(!logic_battery_latch(true,  3700, 3600, 3700), "release at resume");
    CHECK( logic_battery_latch(true,  0,    3600, 3700), "no reading keeps state");
}

static void test_due(void)
{
    CHECK(logic_due(0, 30) && logic_due(30, 30) && !logic_due(29, 30), "every 30");
    CHECK(!logic_due(5, 0), "interval 0 never runs");
}

static void test_version(void)
{
    CHECK( logic_version_newer("3.0.1", "3.0.0"), "patch");
    CHECK( logic_version_newer("v3.1.0", "3.0.9"), "minor with v prefix");
    CHECK( logic_version_newer("10.0.0", "9.9.9"), "numeric not lexical");
    CHECK(!logic_version_newer("3.0.0", "3.0.0"), "equal");
    CHECK(!logic_version_newer("2.9.9", "3.0.0"), "older");
    CHECK( logic_version_newer("3.1", "3.0.5"), "short form");
}

static void test_b64_crc(void)
{
    CHECK(logic_b64_len(0) == 0 && logic_b64_len(1) == 4 && logic_b64_len(3) == 4 &&
          logic_b64_len(4) == 8, "base64 length");
    const uint8_t beef[2] = { 0xBE, 0xEF };
    CHECK(logic_crc8(beef, 2) == 0x92, "Sensirion CRC example 0xBEEF -> 0x92 (got 0x%02X)",
          logic_crc8(beef, 2));
}

int main(void)
{
    test_day_of_year();
    test_sun_bengaluru();
    test_sun_london();
    test_sun_polar();
    test_audio_tone();
    test_audio_hum();
    test_audio_silence_and_short();
    test_night_window();
    test_backoff();
    test_battery_latch();
    test_due();
    test_version();
    test_b64_crc();

    printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
