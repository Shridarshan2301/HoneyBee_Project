#include "rtc_config.h"
#include "sd_card.h"
#include "net.h"
#include "watchdog.h"

static const char* ntpServer1         = "time.google.com";
static const char* ntpServer2         = "pool.ntp.org";
static const long  gmtOffset_sec      = LOCATION_GMT_OFFSET_SEC;
static const int   daylightOffset_sec = 0;

// Consecutive-fault counter for exponential back-off (survives deep sleep)
RTC_DATA_ATTR static uint8_t s_faultCount = 0;

RTC_DS3231 rtc;

bool initRTC() {
    if (!rtc.begin()) {
        Serial.println("[RTC] ERR: DS3231 not found on I2C bus!");
        return false;
    }
    return true;
}

char* Time_(char* buffer) {
    DateTime now = rtc.now();
    sprintf(buffer, "%04d-%02d-%02d %02d:%02d:%02d",
            now.year(), now.month(), now.day(),
            now.hour(), now.minute(), now.second());
    return buffer;
}

bool rtc_needsSync() {
    DateTime now = rtc.now();

    if (!now.isValid()) return true;

    if (now.year()  < 2020 || now.year()  > 2099) return true;
    if (now.month() < 1    || now.month() > 12)   return true;
    if (now.day()   < 1    || now.day()   > 31)   return true;
    if (now.hour()  > 23)                         return true;
    if (now.minute()> 59)                         return true;
    if (now.second()> 59)                         return true;

    return false;
}

bool clock_Synchronization() {
    configTime(gmtOffset_sec, daylightOffset_sec, ntpServer1, ntpServer2);

    Serial.print("[RTC] Waiting for NTP");
    struct tm timeinfo;
    bool got = false;
    for (int i = 0; i < 40; i++) {
        if (getLocalTime(&timeinfo, 500)) { got = true; break; }
        Serial.print(".");
        wdt_feed();
    }
    Serial.println();

    if (!got) {
        Serial.println("[RTC] ERR: NTP sync failed");
        return false;
    }

    rtc.adjust(DateTime(
        timeinfo.tm_year + 1900,
        timeinfo.tm_mon  + 1,
        timeinfo.tm_mday,
        timeinfo.tm_hour,
        timeinfo.tm_min,
        timeinfo.tm_sec));

    char buf[25];
    Serial.print("[RTC] Synced. New time: ");
    Serial.println(Time_(buf));
    return true;
}

bool rtc_syncIfNeeded() {
    if (!rtc_needsSync()) {
        Serial.println("[RTC] Time valid - no sync needed.");
        return true;
    }

    Serial.println("[RTC] Time invalid - syncing via NTP...");
    bool ok = false;
    if (wifi_connect()) {
        ok = clock_Synchronization();
    } else {
        Serial.println("[RTC] WiFi failed - RTC remains unset. Will retry next boot.");
    }
    wifi_off();
    return ok;
}

static void powerDownPeripherals() {
    SD_Sleep();
    digitalWrite(MOSFET_PIN, LOW);
    digitalWrite(SD_CS_PIN, LOW);
}

void goToSleep(uint32_t sleep_duration) {
    wdt_end();
    esp_sleep_enable_timer_wakeup((uint64_t)sleep_duration * 1000000ULL);
    Serial.printf("The system will wake up after %lu seconds\n", (unsigned long)sleep_duration);
    Serial.flush();
    esp_deep_sleep_start();
}

void retrySleep(const char* reason) {
    uint32_t secs = RETRY_BASE_SEC;
    for (uint8_t i = 0; i < s_faultCount && secs < RETRY_MAX_SEC; i++) secs *= 2;
    if (secs > RETRY_MAX_SEC) secs = RETRY_MAX_SEC;
    if (s_faultCount < 255) s_faultCount++;

    Serial.printf("[FAULT] %s - retry #%u in %lu s\n",
                  reason, s_faultCount, (unsigned long)secs);
    powerDownPeripherals();
    goToSleep(secs);
}

void faultsClear() {
    s_faultCount = 0;
}

void lowBatterySleep() {
    Serial.printf("[BATT] Low battery - re-checking in %d s\n", LOW_BATT_RECHECK_SEC);
    powerDownPeripherals();
    goToSleep(LOW_BATT_RECHECK_SEC);
}
