/*
 * logic.h – pure decision functions (no ESP-IDF calls), unit-tested on the host.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ── Day / night window ──────────────────────────────────────────────────
 * now_s        : seconds since local midnight (0…86399)
 * rise/set     : today's sunrise / sunset in minutes after local midnight
 * rise_tomorrow: tomorrow's sunrise in minutes
 * Returns 0 if it is daytime, else the seconds to sleep until sunrise
 * (capped at 24 h). */
uint32_t logic_night_sleep_s(int32_t now_s, int rise, int set, int rise_tomorrow);

/* ── Fault retry back-off ────────────────────────────────────────────────
 * base · 2^failures, capped at max. */
uint32_t logic_backoff_s(uint32_t failures, uint32_t base_s, uint32_t max_s);

/* ── Low-battery latch with hysteresis ───────────────────────────────────
 * Returns the new latch state: latch at/below cutoff, release at/above resume. */
bool logic_battery_latch(bool latched, int mv, int cutoff_mv, int resume_mv);

/* ── Periodic tasks: run when boot % every == 0 ──────────────────────────*/
bool logic_due(uint32_t boot, uint32_t every);

/* ── Semantic version compare: true if `remote` > `local` ("1.2.3", "v1.2") */
bool logic_version_newer(const char *remote, const char *local);

/* ── Base64 encoded length for n input bytes (no line breaks) */
uint32_t logic_b64_len(uint32_t n);

/* ── Sensirion CRC-8 (poly 0x31, init 0xFF), used by the SHT45 */
uint8_t logic_crc8(const uint8_t *data, int len);

#ifdef __cplusplus
}
#endif
