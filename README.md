# HiveSense — Multi-Sensor Honeybee Data Acquisition System

[![Build & Test](https://github.com/Shridarshan2301/HoneyBee_Project/actions/workflows/build.yml/badge.svg)](https://github.com/Shridarshan2301/HoneyBee_Project/actions/workflows/build.yml)
![Platform](https://img.shields.io/badge/platform-ESP32--S3-blue)
![Arduino core](https://img.shields.io/badge/arduino--esp32-3.3.0-teal)
![License](https://img.shields.io/badge/license-MIT-green)

**HiveSense** is a low-power ESP32-S3 field logger that continuously monitors a beehive using **acoustic, gravimetric and micro-climate sensing**. It records hive sound as 24-bit WAV audio and extracts **on-device acoustic features** (FFT band energies, dominant frequency, loudness), tracks hive weight with a load cell, logs temperature and humidity, and delivers the data by **email and/or HTTPS cloud upload**. It spends most of its life in deep sleep, sleeps through the night using **computed sunrise/sunset**, recovers automatically from faults, and can **update its own firmware over the air**.

> Developed as part of the IEEE ESL honeybee monitoring work. Firmware lives in [`HiveSense_Firmware/`](HiveSense_Firmware/). Release history: [CHANGELOG.md](CHANGELOG.md).

---

## Table of Contents

1. [Key Features](#key-features)
2. [System Architecture](#system-architecture)
3. [Hardware](#hardware)
4. [Pin Map](#pin-map)
5. [Firmware Operation](#firmware-operation)
6. [Task Scheduling](#task-scheduling)
7. [Reliability and Fault Recovery](#reliability-and-fault-recovery)
8. [Day / Night Scheduler](#day--night-scheduler)
9. [Power and Battery Management](#power-and-battery-management)
10. [On-Device Audio Features](#on-device-audio-features)
11. [Data Storage (SD Card Layout)](#data-storage-sd-card-layout)
12. [Data Formats](#data-formats)
13. [Data Delivery: Email and Cloud](#data-delivery-email-and-cloud)
14. [Over-the-Air (OTA) Updates](#over-the-air-ota-updates)
15. [Configuration](#configuration)
16. [Building and Flashing](#building-and-flashing)
17. [Testing and CI](#testing-and-ci)
18. [Firmware Modules](#firmware-modules)
19. [Troubleshooting](#troubleshooting)
20. [Repository Structure](#repository-structure)
21. [Limitations and Roadmap](#limitations-and-roadmap)
22. [License](#license)

---

## Key Features

| Category | Details |
|---|---|
| **Acoustic monitoring** | ICS43434 I²S MEMS microphone, 16 kHz **24-bit mono WAV**, 10 s clip every wake cycle, ×5 digital gain with clipping, DMA start-up flush |
| **On-device audio analysis** | 512-point FFT: RMS level (dBFS), dominant frequency, spectral centroid and relative energy in six bee-relevant bands (100–1000 Hz) per clip |
| **Hive weight** | HX711 + load cell in grams; tare offset persisted to SD and RTC RAM, so a reboot never requires emptying the hive |
| **Micro-climate** | Sensirion SHT45 high-precision temperature (°C) and relative humidity (%RH) |
| **Timekeeping** | DS3231 RTC with automatic NTP synchronisation (two NTP servers) |
| **Battery protection** | MAX17043 fuel gauge; cut-off at 3.60 V with **auto-resume above 3.70 V** (hysteresis), hourly re-check — no manual reset needed |
| **Reliability** | Hardware **task watchdog**, bounded I²S/Wi-Fi/HTTP timeouts, **exponential back-off retry** instead of "sleep forever", persistent **event log** of faults and resets |
| **Data delivery** | Gmail SMTP with CSV + WAV attachments, and/or **HTTPS NDJSON upload** to any endpoint; outboxes are cleared only after confirmed delivery |
| **OTA updates** | Pull-based HTTPS firmware update from GitHub Releases, version-checked, loop-protected |
| **Secure credentials** | Secrets kept out of git (`secrets.h`) and stored in ESP32 **NVS**, so public OTA images never contain passwords |
| **Sun-aware operation** | Sunrise/sunset **computed from latitude/longitude** (NOAA/USNO algorithm) — works anywhere, incl. polar day/night |
| **Ultra-low power** | Timer deep sleep between cycles, MOSFET-switched peripheral rail, sensors powered down after use |
| **Engineering** | Modular C++, host-side unit tests, GitHub Actions CI (3 build variants), tagged releases, semantic versioning |

---

## System Architecture

```mermaid
flowchart LR
    subgraph Sensors
        MIC[ICS43434<br/>I²S Microphone]
        LC[Load Cell<br/>+ HX711]
        SHT[SHT45<br/>Temp / RH]
        RTC[DS3231 RTC]
        FG[MAX17043<br/>Fuel Gauge]
    end

    MCU((ESP32-S3<br/>FFT features<br/>watchdog))
    SD[(microSD<br/>logs + outboxes)]
    NVS[(NVS<br/>credentials)]
    WIFI[[Wi-Fi]]
    NTP[NTP]
    MAIL[Gmail SMTP]
    CLOUD[HTTPS endpoint<br/>NDJSON]
    GH[GitHub Releases<br/>OTA image]

    MIC -- I²S --> MCU
    LC -- 2-wire --> MCU
    SHT -- I²C --> MCU
    RTC -- I²C --> MCU
    FG -- I²C --> MCU
    MCU -- SPI --> SD
    MCU --- NVS
    MCU --> WIFI
    WIFI --> NTP
    WIFI --> MAIL
    WIFI --> CLOUD
    GH --> WIFI
```

---

## Hardware

| Component | Part | Interface | Purpose |
|---|---|---|---|
| Microcontroller | ESP32-S3 dev board (≥ 4 MB flash) | — | Main controller, Wi-Fi, deep sleep |
| Microphone | TDK InvenSense **ICS43434** | I²S | Hive acoustics (hum, piping, swarming cues) |
| Weight | Load cell + **HX711** 24-bit ADC | Clock/Data | Hive weight / nectar flow / honey yield |
| Temp & Humidity | Sensirion **SHT45** | I²C (0x44) | Hive micro-climate |
| Real-Time Clock | **DS3231** | I²C (0x68) | Accurate timestamps, survives deep sleep |
| Battery gauge | **MAX17043** | I²C (0x36) | Battery SoC and voltage |
| Storage | microSD card module | SPI | Data logging & audio archive |
| Power switch | Logic-level MOSFET | GPIO | Cuts peripheral power during sleep |
| Power source | 1-cell Li-ion / LiPo, optionally solar-charged | — | Field deployment |

---

## Pin Map

All pins are defined in [`HiveSense_Firmware/config.h`](HiveSense_Firmware/config.h).

| Signal | GPIO | Notes |
|---|---|---|
| SD `CS` / `SCK` / `MISO` / `MOSI` | 13 / 17 / 16 / 15 | Custom SPI bus (`SPIClass spiSD(1)`) |
| HX711 `DOUT` / `SCK` | 3 / 38 | |
| Peripheral MOSFET | 21 | `HIGH` = peripherals powered |
| I²S `BCLK` / `WS` / `DIN` | 4 / 5 / 6 | ICS43434 SCK / WS / SD |
| I²C `SDA` / `SCL` | board default | Shared by DS3231, SHT45, MAX17043 |

> The ICS43434 `L/R` pin must select the **left** slot (`I2S_STD_SLOT_LEFT`).

---

## Firmware Operation

All work happens in `setup()`; every cycle ends in deep sleep and the next wake-up is a fresh boot.

```mermaid
flowchart TD
    A([Wake / power-on]) --> W[Arm watchdog<br/>load credentials from NVS]
    W --> C{DS3231 OK and<br/>time valid?}
    C -- No, after NTP attempt --> R[[Retry sleep<br/>2, 4, 8 … 60 min]]
    C -- Yes --> E{Battery state}
    E -- below 3.60 V --> E1[Low-battery email once] --> LB[[Sleep 1 h, re-check]]
    E -- latched and ≤ 3.70 V --> LB
    E -- OK --> G{SD mounts?}
    G -- No --> R
    G -- Yes --> H{Night?}
    H -- Yes --> H1[Set night flag, good-night email] --> Z2[[Sleep until computed sunrise]]
    H -- No --> K{Boot #0?}
    K -- Yes --> K1[Load-cell tare]
    K -- No --> L[Sensing: audio + features,<br/>weight, temp/RH]
    L --> Q[Queue NDJSON record]
    Q --> T[Comms: email / cloud upload / OTA<br/>one shared Wi-Fi session]
    K1 --> M
    T --> M[Save boot count, clear fault back-off]
    M --> O[[Deep sleep SLEEP_DURATION]]
```

---

## Task Scheduling

Tasks are `ScheduledTask` classes that run when `bootCount % INTERVAL == 0`. Sensing tasks run first, then communication tasks share a single Wi-Fi connection.

| Task | Interval macro | Default | What it does |
|---|---|---|---|
| `AudioTask` | `AUDIO_INTERVAL` | every **1** boot | 10 s WAV to `/Audio/` + feature extraction; TX copy on email boots |
| `LoadCellTask` | `LC_INTERVAL` | every **2** boots | Weight (avg. of 5); also runs on boot 0 to tare |
| `SHT45Task` | `SHT_INTERVAL` | every **15** boots | Temperature / humidity |
| `EmailTask` | `EMAIL_INTERVAL` | every **2000** boots | NTP drift correction + email with all TX files |
| `CloudTask` | `UPLOAD_INTERVAL` | every **40** boots | HTTPS upload of the NDJSON outbox, then OTA check |

With `SLEEP_DURATION = 30 s` + ~10 s recording, one cycle ≈ 40–45 s: audio every ~45 s, weight ~1.5 min, climate ~11 min, cloud upload ~30 min, email ~1 day of daytime operation.

---

## Reliability and Fault Recovery

| Mechanism | Behaviour |
|---|---|
| **Task watchdog** | Armed at boot with `WDT_TIMEOUT_SEC` (180 s). Long loops (recording, Wi-Fi, NTP, SMTP, OTA download) feed it; a genuine hang resets the device instead of draining the battery. |
| **Bounded I/O** | I²S reads time out after 1 s; 5 consecutive failures abort the clip and the WAV header is patched to the real length. Wi-Fi, HTTP and SMTP all have timeouts. |
| **Retry with back-off** | RTC missing, unsyncable clock or SD failure → sleep 2 min, then 4, 8, … up to 60 min, retrying forever. A healthy cycle resets the back-off. |
| **Event log** | `/System/events.log` records abnormal resets (watchdog, panic, brown-out), sensor/Wi-Fi/email/cloud failures and OTA attempts. |
| **Delivery guarantees** | Email and cloud outboxes are deleted only after a confirmed send (SMTP OK / HTTP 2xx). |
| **Power-cut resilience** | Boot counter, tare offset and night flag live on SD; credentials live in NVS. |

---

## Day / Night Scheduler

Sunrise and sunset are **computed** for every date from `SITE_LATITUDE`, `SITE_LONGITUDE` and `LOCATION_GMT_OFFSET_SEC` ([`suncalc.cpp`](HiveSense_Firmware/suncalc.cpp), US Naval Observatory algorithm, zenith 90.833°, ≈ ±2 min). The default site is Bengaluru, and the output matches the original hand-made Meteogram table to within a few minutes.

* **Daytime** → normal operation.
* **Night** → `night_flag.txt` = 1, *Entering Night Sleep* email, peripherals powered down, deep sleep until **tomorrow's** computed sunrise (capped at 24 h).
* **First boot after sunrise** → *Good Morning* email, flag cleared.
* **Polar day / night** is detected and handled (always-on / 24 h sleeps).

---

## Power and Battery Management

* **Deep sleep** between cycles; **MOSFET** on GPIO 21 cuts sensor/SD power; HX711, I²S and Wi-Fi are shut down after use.
* **RTC-RAM caching** of boot count and tare offset avoids SD reads on most wake-ups.
* **Low-battery protection with hysteresis**: at ≤ `BATT_CUTOFF_V` (3.60 V) the device sends **one** alert email and sleeps `LOW_BATT_RECHECK_SEC` (1 h) at a time. It resumes automatically once the voltage exceeds `BATT_RESUME_V` (3.70 V) — ideal for solar-charged installations.

---

## On-Device Audio Features

Computed while recording ([`audio_features.cpp`](HiveSense_Firmware/audio_features.cpp)), with no extra memory for the audio itself (≈ 9 KB working set):

| Feature | Description |
|---|---|
| `RMS_dBFS` | Loudness relative to 24-bit full scale |
| `Peak_Hz` | Dominant frequency in the 100–1000 Hz bee band (31.25 Hz resolution) |
| `Centroid_Hz` | Spectral centroid, 50–2000 Hz |
| `B100_200` … `B600_1000` | Fraction of energy in six bands (sum = 1) |

Method: DC removal → Hann window → 512-point radix-2 FFT → power averaged over all frames of the clip. The colony "hum" typically sits around 200–300 Hz; queen piping and pre-swarm activity shift energy into 400–600 Hz. These compact features are what make long-term trend analysis and ML classification practical without uploading every WAV.

---

## Data Storage (SD Card Layout)

```
/
├── LoadCell/
│   ├── data.csv              permanent weight log
│   └── offset.txt            HX711 tare offset
├── SHT45/
│   └── data.csv              permanent temperature / humidity log
├── Audio/
│   ├── YYYYMMDD_HHMMSS.wav   permanent audio archive
│   └── features.csv          per-clip acoustic features
├── Transmit/                 outboxes – cleared only after confirmed delivery
│   ├── lc_tx.csv
│   ├── sht_tx.csv
│   ├── features_tx.csv
│   ├── cloud_tx.ndjson       (cloud upload enabled)
│   └── Audio/
├── BootCount/
│   ├── count.txt             boot counter
│   └── night_flag.txt        0 = normal, 1 = woke from night sleep
└── System/
    └── events.log            faults, abnormal resets, OTA
```

---

## Data Formats

**`/LoadCell/data.csv`** — `Timestamp,Weight_g`
**`/SHT45/data.csv`** — `Timestamp,Temperature_C,Humidity_pct`

**`/Audio/features.csv`**
```csv
Timestamp,File,RMS_dBFS,Peak_Hz,Centroid_Hz,B100_200,B200_300,B300_400,B400_500,B500_600,B600_1000
2026-05-14 10:32:05,20260514_103205.wav,-38.41,250.0,312.6,0.1820,0.4410,0.1530,0.0980,0.0610,0.0660
```

**`/System/events.log`**
```csv
Timestamp,Event,Detail
2026-05-14 11:02:40,RESET,task_watchdog
2026-05-14 11:30:10,CLOUD_FAIL,http -1
```

**Cloud record (one JSON object per line, NDJSON)** — fields not measured in that cycle are `null`:
```json
{"device":"hive-01","fw":"2.0.0","ts":"2026-05-14 10:32:05","boot":1234,
 "weight_g":15234.57,"temp_c":34.12,"rh_pct":61.37,"batt_soc":87.4,"batt_v":4.012,
 "audio":{"rms_dbfs":-38.41,"peak_hz":250.0,"centroid_hz":312.6,
          "bands":[0.1820,0.4410,0.1530,0.0980,0.0610,0.0660]}}
```

**WAV audio** — RIFF/PCM, 16 kHz, 24-bit signed LE, mono, 10 s (480 044 bytes), ×5 gain with clipping.

---

## Data Delivery: Email and Cloud

Both channels can be enabled independently in `config.h`.

### Email (`ENABLE_EMAIL`, default on)

| Email | Trigger | Contents |
|---|---|---|
| **Sensor + Audio Data** | every `EMAIL_INTERVAL` boots | Battery; `LoadCell_TX.csv`, `SHT45_TX.csv`, `AudioFeatures_TX.csv`, up to 10 WAVs |
| **Entering Night Sleep** | sunset | Battery status |
| **Good Morning** | first boot after night | Battery status |
| **LOW BATTERY** | voltage ≤ cut-off (once per event) | Battery status, auto-resume info |

### Cloud upload (`ENABLE_CLOUD_UPLOAD`, default off)

Every cycle appends a record to `/Transmit/cloud_tx.ndjson`; every `UPLOAD_INTERVAL` boots the whole file is sent as one HTTPS `POST` to `CLOUD_URL`:

```
POST <CLOUD_URL>
Content-Type: application/x-ndjson
X-API-Key:   <CLOUD_API_KEY>
X-Device-Id: hive-01
```

Any receiver that accepts a POST body works — your own API, Node-RED, a Google Apps Script web app writing to Sheets, or an ingestion gateway in front of InfluxDB/Grafana. The outbox is cleared only on HTTP 2xx, so outages lose no data.

---

## Over-the-Air (OTA) Updates

With `ENABLE_OTA = 1` the device, on cloud-task boots:

1. downloads `OTA_VERSION_URL` (plain-text version, e.g. `2.1.0`);
2. if it is **newer** than `FW_VERSION`, downloads `OTA_BIN_URL`, flashes the inactive OTA slot and reboots;
3. remembers a failed version so a bad release can never cause an update loop.

The CI release job publishes exactly these two files (`version.txt`, `HiveSense_Firmware.bin`) on every `v*` tag, so the default URLs `https://github.com/<user>/<repo>/releases/latest/download/…` just work.

**Credentials survive OTA**: CI images are built with placeholder secrets. On the first USB flash (built with your real `secrets.h`) credentials are copied into NVS; later boots — including after OTA — read them from NVS, and placeholder values never overwrite them.

Build with the **Minimal SPIFFS (1.9MB APP with OTA)** partition scheme (`PartitionScheme=min_spiffs`): two 1.9 MB app slots on 4 MB flash. The firmware is ≈ 1.3 MB, so it does **not** fit the default 1.25 MB slot.

---

## Configuration

### 1. Credentials — `secrets.h` (never committed)

```bash
cp HiveSense_Firmware/secrets_example.h HiveSense_Firmware/secrets.h
```

Fill in `secrets.h`:

| Macro | Purpose |
|---|---|
| `WIFI_SSID`, `WIFI_PASS` | Wi-Fi network |
| `AUTHOR_EMAIL`, `AUTHOR_PASSWORD`, `RECIPIENT_EMAIL` | Gmail sender (use a **Gmail App Password**) and recipient |
| `CLOUD_URL`, `CLOUD_API_KEY` | HTTPS upload endpoint and key |
| `OTA_VERSION_URL`, `OTA_BIN_URL` | OTA sources (GitHub Releases by default) |
| `TLS_ROOT_CA` | Optional PEM root CA; `nullptr` = encrypted but not server-authenticated |

`secrets.h` is in `.gitignore`. Without it the firmware still builds (with a warning) using placeholders.

### 2. Main settings — `config.h`

| Macro | Default | Meaning |
|---|---|---|
| `FW_VERSION` / `DEVICE_ID` | `2.0.0` / `hive-01` | Firmware version (must match release tag) / per-hive name |
| `ENABLE_EMAIL` / `ENABLE_CLOUD_UPLOAD` / `ENABLE_OTA` / `ENABLE_WATCHDOG` | 1 / 0 / 0 / 1 | Feature switches (also overridable with `-D` build flags) |
| `SLEEP_DURATION` | 30 s | Deep sleep between daytime cycles |
| `AUDIO_INTERVAL` / `LC_INTERVAL` / `SHT_INTERVAL` | 1 / 2 / 15 | Sensing intervals (boots) |
| `EMAIL_INTERVAL` / `UPLOAD_INTERVAL` | 2000 / 40 | Communication intervals (boots) |
| `RECORD_TIME` / `SAMPLE_RATE` / `AUDIO_DIGITAL_GAIN` | 10 s / 16000 / 5 | Audio capture |
| `CALIBRATION_FACTOR` | 260.03 | HX711 counts per gram |
| `BATT_CUTOFF_V` / `BATT_RESUME_V` / `LOW_BATT_RECHECK_SEC` | 3.60 / 3.70 / 3600 | Battery protection |
| `RETRY_BASE_SEC` / `RETRY_MAX_SEC` | 120 / 3600 | Fault back-off |
| `WDT_TIMEOUT_SEC` | 180 | Watchdog timeout |
| `SITE_LATITUDE` / `SITE_LONGITUDE` / `LOCATION_GMT_OFFSET_SEC` | 12.9716 / 77.5946 / 19800 | Site for sunrise/sunset and NTP |

### 3. Load-cell calibration

1. Deploy with an **empty** platform — boot #0 tares and stores `/LoadCell/offset.txt`.
2. Place a known mass and compare the logged weight.
3. `CALIBRATION_FACTOR_new = CALIBRATION_FACTOR_old × logged / actual`, re-flash.
4. To force a re-tare, delete `offset.txt` and power-cycle.

---

## Building and Flashing

### Requirements

* **Arduino IDE 2.x** or **arduino-cli**
* **ESP32 Arduino core 3.x** (tested **3.3.0**) — required for the `driver/i2s_std.h` API
* ESP32-S3 board with **≥ 4 MB flash**

### Libraries

| Library | Header | Used for |
|---|---|---|
| **HX711** by Bogdan Necula | `HX711.h` | Load cell |
| **RTClib** by Adafruit | `RTClib.h` | DS3231 |
| **Sensirion I2C SHT4x** (+ Sensirion Core) | `SensirionI2cSht4x.h` | SHT45 |
| **ESP Mail Client** by Mobizt | `ESP_Mail_Client.h` | SMTP |
| **SparkFun MAX1704x Fuel Gauge** | `SparkFun_MAX1704x_Fuel_Gauge_Arduino_Library.h` | Battery gauge |

`WiFi`, `HTTPClient`, `HTTPUpdate`, `Preferences`, `SD`, `SPI`, `FS` and `Wire` ship with the ESP32 core.

### Arduino IDE

1. Create `secrets.h` (see Configuration).
2. Open `HiveSense_Firmware/HiveSense_Firmware.ino`.
3. **Tools → Board** → *ESP32S3 Dev Module* (or your board).
4. **Tools → Partition Scheme** → **Minimal SPIFFS (1.9MB APP with OTA/190KB SPIFFS)** — required, the firmware is too large for the default scheme.
5. Upload and open the Serial Monitor at **115200 baud**.

### arduino-cli

```bash
arduino-cli core install esp32:esp32@3.3.0
arduino-cli lib install "HX711" "RTClib" "Sensirion I2C SHT4x" "ESP Mail Client" "SparkFun MAX1704x Fuel Gauge Arduino Library"
arduino-cli compile --fqbn esp32:esp32:esp32s3:PartitionScheme=min_spiffs HiveSense_Firmware
arduino-cli upload  --fqbn esp32:esp32:esp32s3:PartitionScheme=min_spiffs -p <PORT> HiveSense_Firmware
```

### First deployment checklist

- [ ] `secrets.h` filled in, firmware flashed over USB once (provisions NVS)
- [ ] microSD card formatted **FAT32**
- [ ] DS3231 coin cell fitted
- [ ] `SITE_LATITUDE` / `SITE_LONGITUDE` / time zone set for the apiary
- [ ] Wi-Fi reachable at the hive
- [ ] Load-cell platform **empty** on the very first boot
- [ ] Battery above 3.7 V

---

## Testing and CI

**Host unit tests** ([`tests/test_host.cpp`](tests/test_host.cpp)) cover the platform-independent modules — sunrise/sunset (Bengaluru, London, polar day/night, leap years) and audio features (tone detection, RMS accuracy, band energy, silence, short clips):

```bash
cd tests
g++ -std=c++17 -O2 -I../HiveSense_Firmware test_host.cpp \
    ../HiveSense_Firmware/suncalc.cpp ../HiveSense_Firmware/audio_features.cpp -o test_runner
./test_runner
```

**GitHub Actions** ([`.github/workflows/build.yml`](.github/workflows/build.yml)) on every push / PR:

1. runs the unit tests;
2. compiles the firmware in three variants — `default`, `all-features`, `cloud-only`;
3. on a `vX.Y.Z` tag, checks the tag equals `FW_VERSION` and publishes a GitHub Release with `HiveSense_Firmware.bin` + `version.txt` for OTA.

**Releasing:** bump `FW_VERSION` in `config.h`, update `CHANGELOG.md`, commit, then tag `v<version>` and push the tag.

---

## Firmware Modules

| File | Responsibility |
|---|---|
| [`HiveSense_Firmware.ino`](HiveSense_Firmware/HiveSense_Firmware.ino) | Boot sequence, RTC-RAM state, battery protection, `ScheduledTask` classes |
| [`config.h`](HiveSense_Firmware/config.h) | Version, feature switches, pins, intervals, thresholds, site location |
| [`secrets_example.h`](HiveSense_Firmware/secrets_example.h) | Credentials template (copy to `secrets.h`) |
| [`credentials.cpp/.h`](HiveSense_Firmware/credentials.cpp) | NVS-backed runtime credentials, OTA-safe provisioning |
| [`watchdog.cpp/.h`](HiveSense_Firmware/watchdog.cpp) | Task watchdog, reset-reason reporting |
| [`audio.cpp/.h`](HiveSense_Firmware/audio.cpp) | ICS43434 I²S driver with bounded reads |
| [`audio_features.cpp/.h`](HiveSense_Firmware/audio_features.cpp) | FFT-based acoustic features (platform-independent) |
| [`sd_card.cpp/.h`](HiveSense_Firmware/sd_card.cpp) | SD layout, CSV/WAV writers, outboxes, event log, night flag |
| [`loadcell.cpp/.h`](HiveSense_Firmware/loadcell.cpp) | HX711, tare/offset persistence |
| [`temp_hum.cpp/.h`](HiveSense_Firmware/temp_hum.cpp) | SHT45 wrapper |
| [`rtc_config.cpp/.h`](HiveSense_Firmware/rtc_config.cpp) | DS3231, NTP sync, deep sleep, retry back-off, low-battery sleep |
| [`suncalc.cpp/.h`](HiveSense_Firmware/suncalc.cpp) | Sunrise/sunset computation (platform-independent) |
| [`scheduler.cpp/.h`](HiveSense_Firmware/scheduler.cpp) | Day/night logic, night sleep and wake-up |
| [`net.cpp/.h`](HiveSense_Firmware/net.cpp) | Wi-Fi helpers, NDJSON records, HTTPS upload, OTA |
| [`transmission.cpp/.h`](HiveSense_Firmware/transmission.cpp) | SMTP data report and notifications |
| [`file.cpp/.h`](HiveSense_Firmware/file.cpp) | Boot-counter persistence |

---

## Troubleshooting

| Symptom | Likely cause / fix |
|---|---|
| `[FAULT] DS3231 not found - retry #n` | Check RTC wiring/power; the device retries with back-off |
| `[FAULT] clock sync failed` | RTC unset and no Wi-Fi/NTP — check credentials/coverage |
| `[FAULT] SD card mount failed` | Card not FAT32, wiring, or MOSFET rail not powering the SD module |
| `[CRED] … MISSING (placeholders)` | No `secrets.h` was used for the first USB flash |
| `RESET,task_watchdog` in `events.log` | A cycle hung > 180 s — check the lines before it in the serial log |
| Weight drifts / negative | Re-tare (delete `offset.txt`), check wiring, recalibrate |
| `SHT45 read invalid` | I²C wiring; address must be 0x44 |
| `[REC] ERR: microphone not responding` | I²S wiring / mic power / L-R pin |
| `SMTP connect failed` | Use a Gmail **App Password**; port 465 must be open |
| `[CLOUD] FAILED (HTTP …)` | Check `CLOUD_URL`, API key, server logs; data is kept and retried |
| `[OTA] Version check failed` | Release missing or URL wrong; firmware keeps running normally |
| Monitoring paused | Battery ≤ 3.60 V; resumes automatically above 3.70 V |

---

## Repository Structure

```
HoneyBee_Project/
├── .github/workflows/build.yml   CI: tests, 3 firmware builds, releases
├── HiveSense_Firmware/           ESP32-S3 firmware (Arduino sketch)
│   ├── HiveSense_Firmware.ino
│   ├── config.h  secrets_example.h
│   ├── credentials.*  watchdog.*  net.*
│   ├── audio.*  audio_features.*
│   ├── sd_card.*  file.*  loadcell.*  temp_hum.*
│   ├── rtc_config.*  suncalc.*  scheduler.*
│   └── transmission.*
├── tests/test_host.cpp           host-side unit tests
├── docs/HoneyBee_System_Flowchart.xlsx
├── CHANGELOG.md
├── LICENSE
└── README.md
```

---

## Limitations and Roadmap

**Current limitations**

* The OTA image is built for one board/flash layout (ESP32-S3, 4 MB+).
* `TLS_ROOT_CA = nullptr` (default) encrypts traffic but does not authenticate the server — set a root CA for production.
* Hardware-in-the-loop testing is manual; CI verifies builds and pure-logic modules only.
* Email is limited to 10 WAV attachments (Gmail 25 MB limit).

**Roadmap**

* Swarm / queen-loss classifier running on the extracted features (TinyML).
* Captive-portal provisioning (no re-flash to change Wi-Fi).
* MQTT transport and a ready-made Grafana dashboard.
* Multiple SHT45 sensors (brood box, super, ambient) via an I²C multiplexer.
* Solar-charge telemetry and adaptive sampling based on state of charge.

---

## License

Released under the [MIT License](LICENSE).
