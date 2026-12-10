#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include "FS.h"
#include "SD.h"
#include <driver/i2s_std.h>

#include <HX711.h>
#include <RTClib.h>
#include <WiFi.h>
#include <SensirionI2cSht4x.h>
#include <ESP_Mail_Client.h>
#include <SparkFun_MAX1704x_Fuel_Gauge_Arduino_Library.h>

// ── Credentials (kept out of git) ────────────────────────────────────────────
// Copy secrets_example.h → secrets.h and fill in your values.
#if __has_include("secrets.h")
  #include "secrets.h"
#else
  #warning "secrets.h not found - building with placeholder credentials from secrets_example.h"
  #include "secrets_example.h"
#endif

// ── Firmware identity ────────────────────────────────────────────────────────
#define FW_VERSION          "2.0.0"
#define DEVICE_ID           "hive-01"   // unique name per hive, sent with every record

// ── Feature switches (1 = enabled, 0 = disabled) ─────────────────────────────
// Can also be overridden from the build, e.g. -DENABLE_OTA=1
#ifndef ENABLE_EMAIL
#define ENABLE_EMAIL         1   // Gmail reports with CSV + WAV attachments
#endif
#ifndef ENABLE_CLOUD_UPLOAD
#define ENABLE_CLOUD_UPLOAD  0   // HTTPS NDJSON upload to CLOUD_URL
#endif
#ifndef ENABLE_OTA
#define ENABLE_OTA           0   // HTTPS firmware self-update (uses partitions.csv)
#endif
#ifndef ENABLE_WATCHDOG
#define ENABLE_WATCHDOG      1   // hardware task watchdog – reboots a hung cycle
#endif

// ── Pins ─────────────────────────────────────────────────────────────────────
#define SD_CS_PIN           13
#define SD_SCK_PIN          17
#define SD_MISO_PIN         16
#define SD_MOSI_PIN         15

#define HX711_DOUT_PIN       3
#define HX711_SCK_PIN       38
#define MOSFET_PIN          21   // power switch for peripherals

// ICS43434 I²S microphone
#define I2S_BCLK             4   // bit clock
#define I2S_WS               5   // word select / LRCLK
#define I2S_DIN              6   // data in

// ── Load cell ────────────────────────────────────────────────────────────────
#define CALIBRATION_FACTOR  260.03
#define OFFSET_FILE         "/LoadCell/offset.txt"   // persisted tare offset

// ── Deep sleep ───────────────────────────────────────────────────────────────
#define SLEEP_DURATION      30   // seconds between wake-ups (daytime cycle)

// ── Fault recovery (replaces "sleep forever") ────────────────────────────────
// On a hardware fault (RTC / SD missing, clock unsyncable) the device sleeps
// RETRY_BASE_SEC, doubling on each consecutive failure up to RETRY_MAX_SEC.
#define RETRY_BASE_SEC          120
#define RETRY_MAX_SEC           3600

// ── Battery protection ───────────────────────────────────────────────────────
#define BATT_CUTOFF_V           3.600f  // stop monitoring at/below this voltage
#define BATT_RESUME_V           3.700f  // resume only above this (hysteresis)
#define LOW_BATT_RECHECK_SEC    3600    // re-check battery every hour while low

// ── Watchdog ─────────────────────────────────────────────────────────────────
#define WDT_TIMEOUT_SEC         180     // max awake time without a feed

// ── Network ──────────────────────────────────────────────────────────────────
#define WIFI_TIMEOUT_MS         25000
#define SMTP_HOST               "smtp.gmail.com"
#define SMTP_PORT               465
#define HTTP_TIMEOUT_MS         20000

// ── Task schedule (every N boots) ────────────────────────────────────────────
#define LC_INTERVAL      2     // load cell every 2 boots
#define SHT_INTERVAL     15    // SHT45 every 15 boots
#define EMAIL_INTERVAL   2000  // email every 2000 boots
#define AUDIO_INTERVAL   1     // audio every boot
#define UPLOAD_INTERVAL  40    // cloud upload (+ OTA check) every 40 boots (~30 min)

// ── Audio ────────────────────────────────────────────────────────────────────
#define SAMPLE_RATE         16000
#define NUM_CHANNELS        1
#define BITS_PER_SAMPLE     24
#define BYTES_PER_SAMPLE    3
#define RECORD_TIME         10                // seconds per recording
#define BYTE_RATE           (SAMPLE_RATE * NUM_CHANNELS * BYTES_PER_SAMPLE)
#define WAV_DATA_SIZE       (RECORD_TIME * SAMPLE_RATE * BYTES_PER_SAMPLE)
#define WAV_FILE_SIZE       (WAV_DATA_SIZE + 44)
#define I2S_BUFFER_SAMPLES  512               // samples per DMA read chunk (= FFT size)
#define I2S_READ_TIMEOUT_MS 1000              // per-read timeout (no more infinite waits)
#define I2S_MAX_FAILED_READS 5                // abort the clip after this many timeouts
#define AUDIO_DIGITAL_GAIN  5                 // applied to the stored WAV only

// ── Location (sunrise / sunset are computed from these) ──────────────────────
#define SITE_LATITUDE            12.9716   // degrees, +N  (default: Bengaluru)
#define SITE_LONGITUDE           77.5946   // degrees, +E
#define LOCATION_GMT_OFFSET_SEC  19800     // IST = UTC+5:30

#endif // CONFIG_H
