#include "scheduler.h"
#include "suncalc.h"
#include "rtc_config.h"
#include "config.h"
#include "transmission.h"
#include "sd_card.h"

extern RTC_DS3231 rtc;
extern bool  g_lipoOK;
extern float g_battSOC;
extern float g_battVoltage;

static const double TZ_HOURS = LOCATION_GMT_OFFSET_SEC / 3600.0;

// ── Public API ────────────────────────────────────────────────────────────────

SunTimes scheduler_get_for_date(uint16_t year, uint8_t month, uint8_t day) {
    SunTimes r = { 6, 0, 18, 0, SUN_OK };   // safe fallback: 06:00 – 18:00
    int rise = 0, set = 0;
    SunResult res = sun_compute(year, month, day,
                                SITE_LATITUDE, SITE_LONGITUDE, TZ_HOURS,
                                &rise, &set);
    r.status = res;
    if (res == SUN_OK) {
        r.sunrise_h = (uint8_t)(rise / 60);
        r.sunrise_m = (uint8_t)(rise % 60);
        r.sunset_h  = (uint8_t)(set / 60);
        r.sunset_m  = (uint8_t)(set % 60);
    }
    return r;
}

bool scheduler_is_daytime(const DateTime& now) {
    SunTimes t = scheduler_get_for_date(now.year(), now.month(), now.day());
    if (t.status == SUN_ALWAYS_UP)   return true;
    if (t.status == SUN_ALWAYS_DOWN) return false;

    const uint16_t nowMin     = now.hour()  * 60 + now.minute();
    const uint16_t sunriseMin = t.sunrise_h * 60 + t.sunrise_m;
    const uint16_t sunsetMin  = t.sunset_h  * 60 + t.sunset_m;
    return nowMin >= sunriseMin && nowMin < sunsetMin;
}

void scheduler_print_daytime_window() {
    DateTime now = rtc.now();
    if (now.year() < 2020 || now.year() > 2099) {
        Serial.println("[SCHED] WARN: RTC not set – cannot print daytime window.");
        return;
    }
    SunTimes t = scheduler_get_for_date(now.year(), now.month(), now.day());
    Serial.printf("[SCHED] Today's window (%.4f, %.4f): %02u:%02u – %02u:%02u\n",
                  SITE_LATITUDE, SITE_LONGITUDE,
                  t.sunrise_h, t.sunrise_m, t.sunset_h, t.sunset_m);
}

void scheduler_check_and_sleep_if_night() {

    // ── Wake-up check ────────────────────────────────────────────────────────
    // Flag = 1 means we just woke from a scheduled night sleep: send the
    // Good-Morning email, clear the flag and continue with daytime tasks.
    uint8_t nightFlag = readNightSleepFlag();

    if (nightFlag == 1) {
        Serial.println("[SCHED] Woke from night sleep.");
#if ENABLE_EMAIL
        int socInt = g_lipoOK ? (int)g_battSOC : -1;
        float volt = g_lipoOK ? g_battVoltage : -1.0f;
        Send_WakeupEmail(socInt, volt);
#endif
        writeNightSleepFlag(0);
        return;
    }

    DateTime now = rtc.now();
    if (scheduler_is_daytime(now)) return;

    // ── Night: sleep until the next computed sunrise ────────────────────────
    SunTimes today = scheduler_get_for_date(now.year(), now.month(), now.day());
    DateTime target(now.year(), now.month(), now.day(), today.sunrise_h, today.sunrise_m, 0);

    if (now >= target) {   // evening → use tomorrow's sunrise
        DateTime tomorrow = now + TimeSpan(1, 0, 0, 0);
        SunTimes next = scheduler_get_for_date(tomorrow.year(), tomorrow.month(), tomorrow.day());
        target = DateTime(tomorrow.year(), tomorrow.month(), tomorrow.day(),
                          next.sunrise_h, next.sunrise_m, 0);
    }

    // Polar night or bad maths: never sleep more than 24 h in one go
    uint32_t seconds = (target.unixtime() > now.unixtime())
                     ? (uint32_t)(target.unixtime() - now.unixtime()) : 60;
    if (seconds > 86400UL) seconds = 86400UL;

    Serial.printf("[SCHED] Night. Sleeping %lu s until %04d-%02d-%02d %02d:%02d\n",
                  (unsigned long)seconds, target.year(), target.month(), target.day(),
                  target.hour(), target.minute());

    // Persist flag on SD *before* sleeping so it survives a full power cut
    writeNightSleepFlag(1);

#if ENABLE_EMAIL
    int   socInt = g_lipoOK ? (int)g_battSOC : -1;
    float volt   = g_lipoOK ? g_battVoltage  : -1.0f;
    Send_NightSleep_Email(socInt, volt);
#endif

    // Release SD / sensors for the long night sleep
    SD_Sleep();
    digitalWrite(MOSFET_PIN, LOW);
    digitalWrite(SD_CS_PIN, LOW);
    goToSleep(seconds);
}
