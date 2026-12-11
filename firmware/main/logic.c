#include "logic.h"
#include <stdlib.h>
#include <ctype.h>

#define DAY_S  86400

uint32_t logic_night_sleep_s(int32_t now_s, int rise, int set, int rise_tomorrow)
{
    const int32_t rise_s = rise * 60, set_s = set * 60;
    int64_t wait;
    if (now_s < rise_s) {
        wait = rise_s - now_s;                                  /* before dawn */
    } else if (now_s >= set_s) {
        wait = (int64_t)DAY_S - now_s + rise_tomorrow * 60;     /* after dusk  */
    } else {
        return 0;                                               /* daytime     */
    }
    if (wait < 60)    wait = 60;
    if (wait > DAY_S) wait = DAY_S;
    return (uint32_t)wait;
}

uint32_t logic_backoff_s(uint32_t failures, uint32_t base_s, uint32_t max_s)
{
    uint64_t d = base_s;
    for (uint32_t i = 0; i < failures && d < max_s; i++) d *= 2;
    return (uint32_t)(d > max_s ? max_s : d);
}

bool logic_battery_latch(bool latched, int mv, int cutoff_mv, int resume_mv)
{
    if (mv <= 0) return latched;              /* no reading: keep state */
    if (latched)  return mv < resume_mv;
    return mv <= cutoff_mv;
}

bool logic_due(uint32_t boot, uint32_t every)
{
    return every > 0 && (boot % every) == 0;
}

static const char *parse_part(const char *s, long *out)
{
    *out = 0;
    while (*s && !isdigit((unsigned char)*s) && *s != '.') s++;
    if (isdigit((unsigned char)*s)) {
        char *end;
        *out = strtol(s, &end, 10);
        s = end;
    }
    if (*s == '.') s++;
    return s;
}

bool logic_version_newer(const char *remote, const char *local)
{
    if (!remote || !local) return false;
    if (*remote == 'v' || *remote == 'V') remote++;
    if (*local == 'v' || *local == 'V') local++;
    for (int i = 0; i < 3; i++) {
        long r, l;
        remote = parse_part(remote, &r);
        local  = parse_part(local, &l);
        if (r != l) return r > l;
    }
    return false;
}

uint32_t logic_b64_len(uint32_t n)
{
    return ((n + 2) / 3) * 4;
}

uint8_t logic_crc8(const uint8_t *data, int len)
{
    uint8_t crc = 0xFF;
    for (int i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) {
            crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x31) : (uint8_t)(crc << 1);
        }
    }
    return crc;
}
