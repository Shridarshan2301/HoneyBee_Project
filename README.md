# HiveSense — Multi-Sensor Honeybee Data Acquisition System

[![Build & Test](https://github.com/Shridarshan2301/HoneyBee_Project/actions/workflows/build.yml/badge.svg)](https://github.com/Shridarshan2301/HoneyBee_Project/actions/workflows/build.yml)
![Platform](https://img.shields.io/badge/platform-ESP32--S3-blue)
![Framework](https://img.shields.io/badge/ESP--IDF-v5.5-red)
![License](https://img.shields.io/badge/license-MIT-green)

A low-power, battery-operated beehive monitor built on the ESP32-S3 in native
**ESP-IDF**. It wakes on a timer, records hive sound, weighs the hive, measures
temperature and humidity, checks its own battery, timestamps everything
against a battery-backed clock, and stores it on an SD card. On a schedule it
joins Wi-Fi and delivers the queued data to **Google Drive and Google Sheets**,
with optional email. Between cycles it is in deep sleep with the sensor power
rail switched off, and it sleeps from sunset to sunrise.

![HiveSense prototype deployed at a hive](docs/images/field_trial_setup.webp)
*Field-trial prototype at a hive: FireBeetle 2 ESP32-S3, microSD module, DS3231
RTC, LiPo cell, and the load-cell / microphone / SHT45 wiring to the hive.*

---

## Abstract

HiveSense treats data integrity as more important than availability:

- Every reading is written to the SD card **before** any transmission is tried.
- Nothing is deleted from the transmit queue until the receiver **confirms** it.
- Faults that would produce misleading data (no trusted time, no SD card)
  lead to a timed retry with exponential back-off, never to undated records.
- A hardware watchdog resets the node if any step hangs, and a bad firmware
  update rolls itself back.

Beyond raw logging, the node computes **acoustic features on the device**
(sound level, dominant frequency, spectral centroid, energy in six bands from
100 Hz to 1 kHz) for every clip. These are the measures used in research on
colony activity, queen loss and swarming, and they are a few bytes per clip
instead of a 480 kB WAV.

## Field Results

| | |
|---|---|
| **Firmware** | Original (Arduino) firmware, same hardware and sensors |
| **Power** | One 2000 mAh LiPo cell |
| **Duty cycle** | Weight every minute · temperature/humidity every 15 min · 10 s audio clip every 30 s · upload every 3 h |
| **Result** | One full day of continuous operation on a single charge |

This was an aggressive duty cycle chosen to stress the system: audio every
30 seconds dominates the energy budget. The v3 ESP-IDF firmware adds
power-rail hold in deep sleep, night sleep from sunset to sunrise, and
configurable intervals, which should extend battery life considerably at
realistic settings. **The v3 firmware has not yet been field-tested; its
battery-life figures will be added here once measured.**

## Applications

The design is a general long-term field logger. The beehive is the first
application; every sensor is optional, so the same node fits:

- **Apiculture**: colony weight (nectar flow, swarming, robbing), brood-nest
  climate, colony sound.
- **Agriculture and greenhouses**: crop microclimate, weight of growing media,
  pump and fan noise.
- **Stored goods and silos**: grain or feed weight with storage climate.
- **Ecology**: acoustic surveys of birds, insects and frogs, with climate data.
- **Structural monitoring**: load trends on a beam, tank or shelf.
- **Education**: a compact reference for low-power ESP-IDF design (deep sleep,
  power gating, SD logging, HTTPS upload, OTA, unit tests and CI).

---

## Table of Contents

1. [Key Features](#key-features)
2. [Quick Start](#quick-start)
3. [Hardware](#hardware)
4. [Operating Cycle](#operating-cycle)
5. [Reliability and Fault Recovery](#reliability-and-fault-recovery)
6. [Data Path](#data-path)
7. [Google Drive and Sheets Setup](#google-drive-and-sheets-setup)
8. [Configuration](#configuration)
9. [SD Card Layout and Data Formats](#sd-card-layout-and-data-formats)
10. [On-Device Audio Features](#on-device-audio-features)
11. [Over-the-Air Updates](#over-the-air-updates)
12. [Testing and CI](#testing-and-ci)
13. [Source Layout](#source-layout)
14. [Troubleshooting](#troubleshooting)
15. [Roadmap](#roadmap)
16. [License](#license)

---

## Key Features

| Area | What HiveSense does |
|---|---|
| **Sensing** | Hive sound (I²S MEMS mic, 16 kHz / 24-bit), weight (load cell + HX711), temperature and humidity (SHT45), battery voltage and charge (MAX17043) |
| **Optional sensors** | Each sensor is detected at boot; missing ones are skipped, not logged as failures |
| **Timekeeping** | DS3231 with oscillator-stop check → ESP32 internal clock → NTP. No trusted time, no data |
| **Power** | Deep sleep between cycles; sensor rail switched off **and held off** through sleep; sunset-to-sunrise night sleep computed for any latitude/longitude |
| **Battery** | Low-battery cut-off with hysteresis; resumes automatically when the cell recovers (e.g. solar charging) |
| **Reliability** | Task watchdog, exponential back-off on faults, event log, bounded timeouts on every I/O |
| **Delivery** | Google Drive + Sheets via Apps Script (one file per request, deleted only after confirmation); optional email with attachments; status alerts |
| **Analysis** | On-device FFT audio features for every clip |
| **Updates** | HTTPS OTA from GitHub Releases with automatic rollback |
| **Security** | No secrets in source; credentials kept in NVS flash so OTA images never contain or erase them |
| **Engineering** | Native ESP-IDF, all settings in `menuconfig`, 53 host unit tests, GitHub Actions CI with 3 build variants and automatic releases |

---

## Quick Start

Requires **ESP-IDF v5.5** (tested with v5.5.6) and an ESP32-S3 with 4 MB flash.

```bash
git clone https://github.com/Shridarshan2301/HoneyBee_Project.git
cd HoneyBee_Project/firmware
cp secrets.defaults.example secrets.defaults   # git-ignored: Wi-Fi, Drive, SMTP
idf.py set-target esp32s3
idf.py menuconfig        # optional: "HiveSense" menu – schedule, pins, features
idf.py build flash monitor
```

If you change `secrets.defaults` after the first build, delete `sdkconfig` and
rebuild, or edit the values in `menuconfig → HiveSense → Credentials`.

**First deployment checklist**

1. Set your site's latitude, longitude and time zone (`menuconfig → HiveSense → Location and time`).
2. Calibrate the load cell (see [Configuration](#configuration)).
3. Leave the scale **empty** on the first boot: it tares and stores the offset.
4. Set up the Drive receiver and check the first upload arrives.
5. Check `/System/events.log` on the SD card after the first day.

---

## Hardware

| Quantity | Device | Interface |
|---|---|---|
| Temperature, relative humidity | Sensirion SHT45 | I²C `0x44` |
| Weight | Strain-gauge load cell + HX711 24-bit ADC | 2-wire GPIO |
| Hive sound | TDK InvenSense ICS-43434 MEMS microphone | I²S |
| Battery voltage, state of charge | Maxim MAX17043 fuel gauge | I²C `0x36` |
| Timekeeping | Maxim DS3231 TCXO RTC | I²C `0x68` |
| Storage | microSD (FAT32) | SPI |
| Power switch | Logic-level MOSFET on the sensor rail | GPIO |

Reference board: **DFRobot FireBeetle 2 ESP32-S3**. Default pins (all
changeable in `menuconfig → HiveSense → Pins`):

| Function | GPIO | Function | GPIO |
|---|---|---|---|
| I²C SDA | 1 | SD CS | 13 |
| I²C SCL | 2 | SD SCK | 17 |
| HX711 DOUT | 3 | SD MISO | 16 |
| HX711 SCK | 38 | SD MOSI | 15 |
| I²S BCLK | 4 | Sensor rail MOSFET | 21 |
| I²S WS | 5 | | |
| I²S DATA | 6 | | |

---

## Operating Cycle

Each wake-up is one complete, stateless run that ends in deep sleep:

1. **Power up**: switch the sensor rail on (releasing the sleep hold).
2. **Battery**: read the fuel gauge first. At or below the cut-off (3.60 V) the
   node logs it, sends one alert and sleeps for an hour at a time until the
   cell is back above 3.70 V, then resumes by itself.
3. **Time**: load a trusted time (see below). With none, retry later.
4. **Storage**: mount the SD card. If it fails, retry later.
5. **Day/night**: compute sunrise and sunset for the site. At night, send one
   notice and sleep straight through to sunrise; send a good-morning notice on waking.
6. **Scheduled tasks**: a persistent boot counter acts as a modular clock, and
   each task runs every N boots:
   - **Audio**: record a WAV clip and compute its acoustic features.
   - **Load**: read the HX711 against the stored tare offset.
   - **Climate**: read the SHT45 (CRC-checked) and log the battery.
   - **Upload**: join Wi-Fi, resync time over NTP, deliver the queue, check for OTA, radio off.
7. **Sleep**: save the counter, unmount the card, cut the rail, hold it off, deep sleep.

Default schedule (30 s sleep): audio every boot, load every 2 boots, climate
every 30 boots, upload every 360 boots. The boot counter and tare offset live
in RTC memory (survive deep sleep) and are mirrored to the SD card (survive
power loss).

---

## Reliability and Fault Recovery

| Situation | Behaviour |
|---|---|
| Any step hangs (I²S, Wi-Fi, TLS, SD) | Task watchdog (180 s) resets the chip; the reset reason is logged |
| DS3231 missing | Falls back to the ESP32 clock, which keeps running through deep sleep |
| DS3231 lost power (oscillator-stop flag) | Time is not trusted; ESP32 clock or NTP used and the RTC is repaired |
| No trusted time at all | No data written; retry after 2, 4, 8 … up to 60 min |
| SD card missing or corrupt | Same back-off; recovery is logged |
| Sensor not fitted or not answering | Skipped for that cycle; the rest of the cycle continues |
| Microphone delivers no data | Bounded reads abort the clip; no empty WAV is kept |
| Wi-Fi or upload fails | Data stays in the queue and goes in the next upload cycle |
| Battery low | Logging paused, auto-resume with hysteresis |
| Bad firmware update | Not confirmed before a controlled sleep → bootloader rolls back |
| Peripheral rail floating in sleep | Rail pin driven LOW and latched with GPIO hold |

The DS3231 keeps **UTC**; local time comes from the POSIX `TZ` string, so
daylight-saving zones work. After a power-on the node also syncs NTP once
(when Wi-Fi is configured) to correct drift.

---

## Data Path

```
sensors ──► SD archive (permanent) ──► SD transmit queue ──► Google Drive + Sheets (default)
                                                         └─► email attachments   (optional)
```

- **Archive**: every reading stays on the card forever.
- **Queue**: `/Transmit/` holds what still has to go out. On an upload cycle
  each queued file is sent **in its own request**; it is deleted only when the
  receiver answers `{"ok":true}`. The first failure stops the cycle (saving
  battery), and the rest waits for the next one. Up to 10 WAV clips are sent
  per cycle; clips recorded on upload boots are queued.
- **Status emails** (night, good-morning, low battery, battery recovered) can
  be switched off.

---

## Google Drive and Sheets Setup

About 5 minutes:

1. Open <https://script.google.com>, create a project, paste
   [`tools/drive_upload.gs`](tools/drive_upload.gs).
2. Set `TOKEN` to a long random string; put the same string in
   `CONFIG_HS_DRIVE_TOKEN`.
3. **Deploy → New deployment → Web app**, *Execute as: Me*, *Who has access:
   Anyone*. Authorize when asked.
4. Copy the web-app URL (ends in `/exec`) into `CONFIG_HS_DRIVE_URL`.
5. Open the URL in a browser: it should answer `{"ok":true,...}`.

Results:

- **Drive**: `HiveSense/<device>/csv/*.csv` (appended over time) and
  `HiveSense/<device>/audio/*.wav`.
- **Sheets**: a spreadsheet *HiveSense Data* with one tab per data stream
  (`hive-01-loadcell`, `hive-01-climate`, …) that you can chart directly.

*Anyone* only means the node can call the URL without signing in to Google.
Files go to your own Drive and requests without the token are rejected. After
editing the script, redeploy as a **new version of the same deployment** so
the URL stays the same.

---

## Configuration

Everything is in **`idf.py menuconfig → HiveSense`**:

| Menu | Settings (defaults) |
|---|---|
| Device | Device ID (`hive-01`) |
| Credentials | Wi-Fi, Drive URL and token, SMTP user, password and recipient (set these in `secrets.defaults`) |
| Features | Drive upload (on) · email data (off) · status emails (on) · night sleep (on) · audio features (on) · watchdog (on, 180 s) · OTA (off) · SMTP server (`smtp.gmail.com:465`) |
| Schedule | Sleep 30 s · audio / load / climate / upload every 1 / 2 / 30 / 360 boots · max 10 clips per upload |
| Audio | Clip 10 s · digital gain ×5 (stored WAV only; features use the raw signal) |
| Load cell | Calibration factor (`260.03` counts per gram) · samples per reading (5) |
| Power and fault recovery | Cut-off 3600 mV · resume 3700 mV · low-battery re-check 3600 s · retry 120 s → 3600 s |
| Location and time | `TZ` (`IST-5:30`) · NTP server (`in.pool.ntp.org`) · latitude / longitude (Bengaluru) |
| Pins | All pins in the table above |

**Credentials** live in `firmware/secrets.defaults` (git-ignored). On the first
USB flash they are copied into NVS flash. Firmware built without them (such
as public OTA releases) keeps what is already in NVS, so **updates never
contain or erase your passwords**.

**Load-cell calibration**: with the scale tared, place a known mass *m* (g),
read `raw_counts` from `/LoadCell/data.csv`, and set the calibration factor
to `(raw_counts − offset) / m`, where the offset is in `/LoadCell/offset.txt`.
Delete `offset.txt` to force a new tare on the next boot.

---

## SD Card Layout and Data Formats

```
/LoadCell/data.csv      timestamp,weight_g,raw_counts
/LoadCell/offset.txt    tare offset (raw counts)
/SHT45/data.csv         timestamp,temperature_c,humidity_pct
/Battery/data.csv       timestamp,voltage_v,soc_pct
/Audio/YYYYMMDD_HHMMSS.wav            16 kHz, 24-bit, mono PCM
/Audio/features.csv     timestamp,file,rms_dbfs,peak_hz,centroid_hz,
                        b100_200,b200_300,b300_400,b400_500,b500_600,b600_1000
/System/events.log      timestamp,event   (boots, faults, tare, uploads, OTA, battery)
/System/bootcount.txt   boot counter mirror
/Transmit/*.csv, events_tx.log, Audio/*.wav     delivery queue
```

Timestamps are local time, `YYYY-MM-DD HH:MM:SS`.

---

## On-Device Audio Features

For every clip, while it is being recorded (no extra pass over the file):
DC removal → Hann window → 512-point FFT (31.25 Hz bins) → power averaged
over all frames.

| Feature | Meaning |
|---|---|
| `rms_dbfs` | Overall sound level, dB relative to 24-bit full scale |
| `peak_hz` | Dominant frequency between 100 and 1000 Hz (colony hum is usually 200–300 Hz) |
| `centroid_hz` | Spectral "centre of mass", 50–2000 Hz |
| `b100_200` … `b600_1000` | Fraction of 100–1000 Hz energy in each band (sums to 1) |

Shifts in these bands are reported in the literature around swarming
preparation and queen loss; HiveSense collects the data for that analysis.

---

## Over-the-Air Updates

Enable with `CONFIG_HS_OTA=y`. On upload cycles the node reads `version.txt`
from the latest GitHub Release and, if it is newer than the running
`PROJECT_VER`, downloads `hivesense.bin` over HTTPS (certificate-checked).

- The new image boots in *pending-verify* state and is confirmed only when it
  reaches a controlled deep sleep. If it crashes or the watchdog fires first,
  the **bootloader rolls back** to the previous image.
- A version that failed to install is not retried until a newer one appears.
- Releases are built by CI: bump `PROJECT_VER` in `firmware/CMakeLists.txt`,
  then push a tag `vX.Y.Z` with the same number.

---

## Testing and CI

**Host unit tests** (`tests/test_host.c`, 53 checks, no hardware needed):
sunrise/sunset (Bengaluru, London, polar day and night, leap years), audio
features (tones, colony hum, silence, short clips), night-sleep window,
back-off, battery hysteresis, task scheduling, version comparison, base64
sizing and the SHT45 CRC.

```bash
cd tests
gcc -std=c11 -O2 -I../firmware/main test_host.c ../firmware/main/suncalc.c \
    ../firmware/main/audio_features.c ../firmware/main/logic.c -lm -o test_runner
./test_runner
```

**GitHub Actions** ([`.github/workflows/build.yml`](.github/workflows/build.yml))
runs on every push:

1. Host unit tests.
2. ESP-IDF v5.5.6 builds of three variants: *default*, *all-features* (the
   release image) and *minimal* (SD logging only).
3. On a `v*` tag: checks the tag matches `PROJECT_VER` and publishes
   `hivesense.bin` and `version.txt` as a GitHub Release for OTA.

---

## Source Layout

```
firmware/
  CMakeLists.txt            project, PROJECT_VER
  sdkconfig.defaults        target, partitions, TLS bundle, rollback, watchdog
  secrets.defaults.example  credentials template (copy to secrets.defaults)
  partitions.csv            NVS + two 1.9 MB OTA slots
  main/
    app_main.c              wake → measure → deliver → sleep cycle
    Kconfig.projbuild       the "HiveSense" menuconfig menu
    power.c                 sensor rail with sleep hold, deep sleep
    wdt.c                   task watchdog, reset reasons
    hs_clock.c              time-source selection, NTP
    sensors.c               SHT45, MAX17043, DS3231 drivers
    i2c_bus.c               shared I²C bus (ESP-IDF i2c_master)
    loadcell.c              HX711 driver, tare, calibration
    mic.c                   I²S microphone, WAV writer
    audio_features.c        FFT acoustic features          (host-tested)
    suncalc.c               sunrise / sunset               (host-tested)
    logic.c                 decision logic                 (host-tested)
    scheduler.c             day/night window
    storage.c               SD card, CSV archive and queue, event log
    creds.c                 credentials in NVS
    net.c                   Wi-Fi on demand
    drive.c                 Google Drive upload (streamed base64 JSON)
    mailer.c                SMTP client over TLS with attachments
    report.c                delivery policy, status alerts
    ota.c                   HTTPS OTA with rollback
tools/drive_upload.gs       Google Apps Script receiver (Drive + Sheets)
tests/test_host.c           host unit tests
docs/                       system flowchart, photos
```

---

## Troubleshooting

| Symptom | Check |
|---|---|
| `fault: no valid time source` repeating | DS3231 wiring and coin cell; Wi-Fi credentials for NTP |
| `fault: SD card not available` | Card seated, FAT32, SPI pins |
| `SHT45 not detected` / `HX711 not detected` | Wiring and sensor-rail MOSFET; I²C pull-ups |
| Weight drifts or is negative | Re-tare (delete `/LoadCell/offset.txt`), recalibrate |
| Drive: `script replied: {"ok":false,"error":"unauthorised"}` | Token in the script and in `CONFIG_HS_DRIVE_TOKEN` differ |
| Drive: HTTP 401/403/404 | Deployment access must be *Anyone*; URL must end in `/exec` |
| Email fails at `235` | Gmail needs 2-step verification and an App Password |
| Credentials changed but not used | Delete `sdkconfig` after editing `secrets.defaults`, rebuild |

---

## Roadmap

- Measure v3 battery life and data completeness in the field.
- Solar charging and a weatherproof enclosure with a custom PCB.
- Wi-Fi provisioning without re-flashing (captive portal or BLE).
- Swarm and queen-loss detection from the audio features.
- Multi-hive dashboard on top of the Sheets data.

---

## License

Released under the [MIT License](LICENSE).
