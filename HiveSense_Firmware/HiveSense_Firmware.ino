// =============================================================================
//  HiveSense – Multi-Sensor Honeybee Data Acquisition System
//  ESP32-S3 firmware. See README.md for hardware, configuration and operation.
// =============================================================================
#include "config.h"
#include "loadcell.h"
#include "temp_hum.h"
#include "rtc_config.h"
#include "sd_card.h"
#include "file.h"
#include "transmission.h"
#include "audio.h"
#include "audio_features.h"
#include "scheduler.h"
#include "watchdog.h"
#include "net.h"
#include "credentials.h"
#include <RTClib.h>
#include <Wire.h>
#include <math.h>

extern RTC_DS3231 rtc;

// ── State kept in RTC RAM across deep sleep ──────────────────────────────────
RTC_DATA_ATTR long   savedOffset    = 0;      // load-cell tare offset
RTC_DATA_ATTR bool   offsetReady    = false;  // false after power loss
RTC_DATA_ATTR size_t rtcBootCount   = 0;      // boot counter
RTC_DATA_ATTR bool   rtcBCReady     = false;  // false after power loss
RTC_DATA_ATTR bool   lowBattLatched = false;  // in low-battery standby

// The night-sleep flag is persisted on SD (/BootCount/night_flag.txt) so it
// survives a full power cut – see readNightSleepFlag()/writeNightSleepFlag().

// ── Sensor objects ───────────────────────────────────────────────────────────
T_S_sensor   SHT45;
SFE_MAX1704X lipo;

// Runtime state (non-static so scheduler.cpp can extern them)
bool  g_lipoOK      = false;
float g_battSOC     = -1.0f;
float g_battVoltage = -1.0f;

// Everything measured during one wake cycle (NAN = not measured this boot)
struct CycleContext {
    char          timeStr[25];
    size_t        bootCount = 0;
    float         weight_g  = NAN;
    float         temp_c    = NAN;
    float         rh_pct    = NAN;
    AudioFeatures audio     = {};
};

static bool isDue(size_t bootCount, size_t interval) {
    return interval > 0 && bootCount != 0 && (bootCount % interval) == 0;
}

static void readFuelGauge() {
    g_lipoOK = lipo.begin();
    if (!g_lipoOK) {
        g_battSOC     = -1.0f;
        g_battVoltage = -1.0f;
        Serial.println("WARN: MAX17043 not found - battery readings unavailable");
        return;
    }
    g_battSOC     = (float)lipo.getSOC();
    g_battVoltage = (float)lipo.getVoltage();
    Serial.printf("Battery: %.1f%% / %.3fV\n", g_battSOC, g_battVoltage);
}

static size_t readBootCountSafe() {
    Serial.println("    RTC RAM cold-start - reading boot count from SD...");
    size_t sdCount = BootCount(DIR_BC, "/count.txt");
    if (sdCount == (size_t)-1 || sdCount > 100000000UL) {
        Serial.println("    Boot count missing/invalid on SD - starting from 0");
        sdCount = 0;
        writeBootCount(DIR_BC, "/count.txt", sdCount);
    }
    return sdCount;
}

// =============================================================================
// Scheduled tasks
// =============================================================================
class ScheduledTask {
public:
    virtual const char* name() const = 0;
    virtual bool shouldExecute(size_t bootCount) = 0;
    virtual void execute(CycleContext& ctx) = 0;
    virtual ~ScheduledTask() {}
};

class AudioTask : public ScheduledTask {
public:
    const char* name() const override { return "Audio"; }
    bool shouldExecute(size_t b) override { return isDue(b, AUDIO_INTERVAL); }
    void execute(CycleContext& ctx) override {
        DateTime now = rtc.now();
        init_i2s_mic();
        const bool txCopy = ENABLE_EMAIL && isDue(ctx.bootCount, EMAIL_INTERVAL);
        const char* path = record_wav_file(now, DIR_AUDIO, txCopy, &ctx.audio);
        deinit_i2s_mic();
        if (ctx.audio.valid) AudioFeatures_write(ctx.timeStr, path, ctx.audio);
    }
};

class LoadCellTask : public ScheduledTask {
public:
    const char* name() const override { return "LoadCell"; }
    // Runs on boot 0 too (tare), so not using isDue()
    bool shouldExecute(size_t b) override { return (b % LC_INTERVAL) == 0; }
    void execute(CycleContext& ctx) override {
        LoadCell_Init(savedOffset, offsetReady);
        delay(500);
        float weight = LoadCell_Read();
        if (!offsetReady && savedOffset != 0) {
            offsetReady = true;
            Serial.printf("   [LC] offsetReady set - offset: %ld\n", savedOffset);
        }
        Serial.printf("   Weight: %.2f g\n", weight);
        if (ctx.bootCount == 0) {
            Serial.println("   [Boot 0] Tare only - skipping SD write.");
        } else {
            LoadCell_write(ctx.timeStr, weight);
            ctx.weight_g = weight;
        }
        LoadCell_Sleep();
    }
};

class SHT45Task : public ScheduledTask {
public:
    const char* name() const override { return "SHT45"; }
    bool shouldExecute(size_t b) override { return isDue(b, SHT_INTERVAL); }
    void execute(CycleContext& ctx) override {
        SHT45.init();
        float temp = -999.0f, humi = -999.0f;
        SHT45.readTempHum(temp, humi);
        Serial.printf("   Temp: %.2f C  Humi: %.2f %%\n", temp, humi);
        if (temp != -999.0f && humi != -999.0f) {
            SHT_write(ctx.timeStr, temp, humi);
            ctx.temp_c = temp;
            ctx.rh_pct = humi;
        } else {
            Serial.println("   SHT45 read invalid - skipping SD write");
            logEvent("SENSOR_FAIL", "SHT45 read invalid");
        }
    }
};

class EmailTask : public ScheduledTask {
public:
    const char* name() const override { return "Email"; }
    bool shouldExecute(size_t b) override { return ENABLE_EMAIL && isDue(b, EMAIL_INTERVAL); }
    void execute(CycleContext& /*ctx*/) override {
        if (!wifi_connect()) {
            Serial.println("   WiFi FAILED - skipping email this cycle");
            logEvent("WIFI_FAIL", "email task");
            return;
        }
        clock_Synchronization();   // periodic drift correction
        int   socInt = g_lipoOK ? (int)g_battSOC : -1;
        float volt   = g_lipoOK ? g_battVoltage  : -1.0f;
        if (Send_All_Data_Email(socInt, volt)) {
            Serial.println("   Email sent OK - TX cleared");
        } else {
            Serial.println("   Email FAILED - TX kept for next cycle");
            logEvent("EMAIL_FAIL", "SMTP send failed");
        }
    }
};

class CloudTask : public ScheduledTask {
public:
    const char* name() const override { return "Cloud/OTA"; }
    bool shouldExecute(size_t b) override {
        return (ENABLE_CLOUD_UPLOAD || ENABLE_OTA) && isDue(b, UPLOAD_INTERVAL);
    }
    void execute(CycleContext& /*ctx*/) override {
        if (!wifi_connect()) {
            Serial.println("   WiFi FAILED - upload deferred");
            logEvent("WIFI_FAIL", "cloud task");
            return;
        }
#if ENABLE_CLOUD_UPLOAD
        cloud_upload_outbox();
#endif
#if ENABLE_OTA
        ota_check_and_update();    // reboots on successful update
#endif
    }
};

// =============================================================================
// setup() – one complete wake cycle; always ends in deep sleep
// =============================================================================
void setup() {
    Serial.begin(115200);
    delay(1500);

    pinMode(MOSFET_PIN, OUTPUT);
    pinMode(SD_CS_PIN,  OUTPUT);
    digitalWrite(MOSFET_PIN, HIGH);
    delay(100);

    Serial.printf("\n  HiveSense %s  [%s]  reset: %s\n",
                  FW_VERSION, DEVICE_ID, resetReasonStr());
    wdt_begin();
    credentials_load();

    // -- [1] RTC ---------------------------------------------------------------
    Serial.println("[1] RTC...");
    Wire.begin();
    if (!initRTC()) retrySleep("DS3231 not found");

    if (rtc_needsSync()) {
        Serial.println("WARN: RTC invalid - attempting WiFi clock sync...");
        rtc_syncIfNeeded();
        if (rtc_needsSync()) retrySleep("clock sync failed");
    }

    CycleContext ctx;
    Time_(ctx.timeStr);
    Serial.printf("Time: %s\n", ctx.timeStr);

    // -- [2] Fuel gauge / battery protection ------------------------------------
    Serial.println("[2] Fuel gauge...");
    readFuelGauge();
    if (g_lipoOK) {
        if (lowBattLatched) {
            if (g_battVoltage <= BATT_RESUME_V) lowBatterySleep();
            Serial.println("Battery recovered - resuming monitoring.");
            lowBattLatched = false;
        } else if (g_battVoltage <= BATT_CUTOFF_V) {
            Serial.printf("CRITICAL: Battery <= %.3fV\n", BATT_CUTOFF_V);
            lowBattLatched = true;
#if ENABLE_EMAIL
            Send_LowBattery_Email((int)g_battSOC, g_battVoltage);   // once per event
#endif
            lowBatterySleep();
        }
    }

    // -- [3] SD card ------------------------------------------------------------
    Serial.println("[3] SD card...");
    if (!Init_SD()) retrySleep("SD card mount failed");

    if (resetWasAbnormal()) logEvent("RESET", resetReasonStr());

    // -- [4] Day / night scheduler ---------------------------------------------
    Serial.println("[4] Scheduler check...");
    scheduler_check_and_sleep_if_night();   // does not return at night
    scheduler_print_daytime_window();

    // -- [5] Boot counter -------------------------------------------------------
    if (!rtcBCReady) {
        rtcBootCount = readBootCountSafe();
        rtcBCReady   = true;
    }
    ctx.bootCount = rtcBootCount;

    // -- [6] Load-cell offset ---------------------------------------------------
    if (!offsetReady) {
        long sdOffset = 0;
        if (LoadCell_ReadOffsetFromSD(&sdOffset)) {
            savedOffset = sdOffset;
            offsetReady = true;
            Serial.printf("[6] Offset restored from SD: %ld\n", savedOffset);
        } else {
            Serial.println("[6] No offset on SD yet - will tare on boot 0.");
        }
    }

    // -- [7] Scheduled tasks ----------------------------------------------------
    Serial.printf("\n=========== BOOT #%u ===========\n", (unsigned)ctx.bootCount);

    AudioTask    audioTask;
    LoadCellTask lcTask;
    SHT45Task    shtTask;
    EmailTask    emailTask;
    CloudTask    cloudTask;

    if (ctx.bootCount == 0) {
        Serial.println("[7] Boot 0 - load-cell tare only.");
        lcTask.execute(ctx);
    } else {
        // Sensing first …
        ScheduledTask* sensing[] = { &audioTask, &lcTask, &shtTask };
        for (auto* t : sensing) {
            if (t->shouldExecute(ctx.bootCount)) {
                Serial.printf(">> %s\n", t->name());
                t->execute(ctx);
                wdt_feed();
            }
        }

#if ENABLE_CLOUD_UPLOAD
        // … queue this cycle's record for the cloud …
        char json[512];
        build_record_json(json, sizeof(json), ctx.timeStr, ctx.bootCount,
                          ctx.weight_g, ctx.temp_c, ctx.rh_pct,
                          g_lipoOK ? g_battSOC : NAN, g_lipoOK ? g_battVoltage : NAN,
                          ctx.audio.valid ? &ctx.audio : nullptr,
                          resetWasAbnormal() ? resetReasonStr() : nullptr);
        cloudOutbox_append(json);
#endif

        // … then communication (shares one Wi-Fi session)
        ScheduledTask* comms[] = { &emailTask, &cloudTask };
        for (auto* t : comms) {
            if (t->shouldExecute(ctx.bootCount)) {
                Serial.printf(">> %s\n", t->name());
                t->execute(ctx);
                wdt_feed();
            }
        }
        wifi_off();
    }

    // -- [8] Persist boot count -------------------------------------------------
    rtcBootCount++;
    writeBootCount(DIR_BC, "/count.txt", rtcBootCount);
    faultsClear();   // healthy cycle → reset retry back-off

    // -- [9] Sleep --------------------------------------------------------------
    SD_Sleep();
    digitalWrite(MOSFET_PIN, LOW);
    digitalWrite(SD_CS_PIN, LOW);
    Serial.printf("[9] Cycle done in %lu ms - deep sleep %d s\n",
                  millis(), SLEEP_DURATION);
    goToSleep(SLEEP_DURATION);
}

void loop() { }
