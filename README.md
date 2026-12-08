# 🐝 HiveSense — Multi-Sensor Honeybee Data Acquisition System

**HiveSense** is a low-power, solar/battery-friendly ESP32-S3 field logger that continuously monitors a beehive using **acoustic, gravimetric and micro-climate sensing**. It records hive sound as 24-bit WAV audio, tracks hive weight with a load cell, logs internal temperature and humidity, and periodically emails the collected data to the beekeeper — all while spending most of its life in deep sleep and automatically shutting down at night.

> Developed as part of the IEEE ESL honeybee monitoring work. Firmware lives in [`HiveSense_Firmware/`](HiveSense_Firmware/).

---

## Table of Contents

1. [Key Features](#-key-features)
2. [System Architecture](#-system-architecture)
3. [Hardware](#-hardware)
4. [Pin Map](#-pin-map)
5. [Firmware Operation](#-firmware-operation)
6. [Task Scheduling](#-task-scheduling)
7. [Day / Night Scheduler](#-day--night-scheduler)
8. [Power & Battery Management](#-power--battery-management)
9. [Data Storage (SD Card Layout)](#-data-storage-sd-card-layout)
10. [Data Formats](#-data-formats)
11. [Email Reporting](#-email-reporting)
12. [Firmware Modules](#-firmware-modules)
13. [Configuration](#-configuration)
14. [Building & Flashing](#-building--flashing)
15. [Serial Monitor Output](#-serial-monitor-output)
16. [Troubleshooting](#-troubleshooting)
17. [Repository Structure](#-repository-structure)
18. [Known Limitations & Roadmap](#-known-limitations--roadmap)
19. [License](#-license)

---

## ✨ Key Features

| Category | Details |
|---|---|
| **Acoustic monitoring** | ICS43434 I²S MEMS microphone, 16 kHz, **24-bit mono WAV**, 10 s clip every wake cycle, ×5 digital gain with clipping protection, DMA start-up flush to remove silent leading samples |
| **Hive weight** | HX711 + load cell, calibrated in grams, tare offset persisted to SD and RTC RAM so the hive never needs to be emptied to re-tare after a reboot |
| **Micro-climate** | Sensirion SHT45 high-precision temperature (°C) and relative humidity (%RH) |
| **Timekeeping** | DS3231 RTC, automatic NTP synchronisation over Wi-Fi when the RTC time is invalid |
| **Battery telemetry** | MAX17043 fuel gauge (state-of-charge % and cell voltage), low-battery alert & protective shutdown at ≤ 3.600 V |
| **Local storage** | microSD card: permanent CSV logs + WAV archive, plus a separate *transmit buffer* |
| **Remote reporting** | Gmail SMTP (SSL, port 465) email with CSV + WAV attachments; transmit buffer is only cleared after a confirmed send |
| **Ultra-low power** | Timer-based ESP32 deep sleep between cycles; MOSFET-switched peripheral power rail |
| **Sun-aware operation** | Built-in monthly sunrise/sunset table with day-by-day interpolation; sleeps through the night and sends *Good-night* / *Good-morning* notifications |
| **Power-cut resilient** | Boot counter, tare offset and night-sleep flag are stored on the SD card and restored after a full power loss |

---

## 🏗 System Architecture

```mermaid
flowchart LR
    subgraph Sensors
        MIC[ICS43434<br/>I²S Microphone]
        LC[Load Cell<br/>+ HX711]
        SHT[SHT45<br/>Temp / RH]
        RTC[DS3231 RTC]
        FG[MAX17043<br/>Fuel Gauge]
    end

    MCU((ESP32-S3))
    SD[(microSD Card)]
    WIFI[[Wi-Fi]]
    NTP[NTP Server]
    MAIL[Gmail SMTP]
    KEEPER[👤 Beekeeper inbox]

    MIC -- I²S --> MCU
    LC -- 2-wire --> MCU
    SHT -- I²C --> MCU
    RTC -- I²C --> MCU
    FG -- I²C --> MCU
    MCU -- SPI --> SD
    MCU --> WIFI
    WIFI --> NTP
    WIFI --> MAIL --> KEEPER
```

---

## 🔩 Hardware

| Component | Part | Interface | Purpose |
|---|---|---|---|
| Microcontroller | ESP32-S3 development board | — | Main controller, Wi-Fi, deep sleep |
| Microphone | TDK InvenSense **ICS43434** | I²S | Hive acoustics (buzzing, piping, swarming cues) |
| Weight | Load cell + **HX711** 24-bit ADC | Clock/Data | Hive weight / nectar flow / honey yield |
| Temp & Humidity | Sensirion **SHT45** | I²C (0x44) | Hive micro-climate |
| Real-Time Clock | **DS3231** | I²C | Accurate timestamps, survives deep sleep |
| Battery gauge | **MAX17043** (SparkFun MAX1704x) | I²C | Battery SoC and voltage |
| Storage | microSD card module | SPI | Data logging & audio archive |
| Power switch | Logic-level MOSFET | GPIO | Cuts peripheral power during sleep |
| Power source | Single-cell Li-ion / LiPo (optionally solar-charged) | — | Field deployment |

---

## 📌 Pin Map

All pins are defined in [`HiveSense_Firmware/config.h`](HiveSense_Firmware/config.h).

| Signal | GPIO | Notes |
|---|---|---|
| SD `CS` | 13 | |
| SD `SCK` | 17 | Custom SPI bus (`SPIClass spiSD(1)`) |
| SD `MISO` | 16 | |
| SD `MOSI` | 15 | |
| HX711 `DOUT` | 3 | |
| HX711 `SCK` | 38 | |
| Peripheral MOSFET | 21 | `HIGH` = peripherals powered |
| I²S `BCLK` | 4 | ICS43434 SCK |
| I²S `WS` / LRCLK | 5 | ICS43434 WS |
| I²S `DIN` | 6 | ICS43434 SD (data out of mic) |
| I²C `SDA` / `SCL` | board default | Shared by DS3231, SHT45, MAX17043 (`Wire.begin()`) |

> The ICS43434 `L/R` select pin must be tied so the mic outputs on the **left** slot (the firmware reads `I2S_STD_SLOT_LEFT`).

---

## ⚙ Firmware Operation

The entire application runs inside `setup()`; every cycle ends in deep sleep and the next wake-up is a fresh boot. `loop()` is intentionally empty.

```mermaid
flowchart TD
    A([Wake / Power-on]) --> B[Power peripherals via MOSFET]
    B --> C{DS3231 found?}
    C -- No --> Z1[[Forever sleep]]
    C -- Yes --> D{RTC time valid?}
    D -- No --> D1[Wi-Fi + NTP sync]
    D1 --> D2{Valid now?}
    D2 -- No --> Z1
    D2 -- Yes --> E
    D -- Yes --> E[Read MAX17043 fuel gauge]
    E --> F{Battery ≤ 3.600 V?}
    F -- Yes --> F1[Send LOW BATTERY email] --> Z1
    F -- No --> G{SD card mounts?}
    G -- No --> Z1
    G -- Yes --> H{Night flag = 1?}
    H -- Yes --> H1[Send Good-Morning email<br/>clear flag] --> J
    H -- No --> I{Between sunrise<br/>and sunset?}
    I -- No --> I1[Set night flag<br/>Send Good-Night email] --> Z2[[Deep sleep until sunrise]]
    I -- Yes --> J[Restore boot count<br/>& load-cell offset]
    J --> K{Boot #0?}
    K -- Yes --> K1[Load-cell tare only]
    K -- No --> L[Run due tasks:<br/>Audio · Load cell · SHT45 · Email]
    K1 --> M
    L --> M[Increment & save boot count]
    M --> N[Unmount SD, cut peripheral power]
    N --> O[[Deep sleep SLEEP_DURATION s]]
    O --> A
```

### Setup stages (as printed on Serial)

| Stage | Action |
|---|---|
| `[1] RTC` | Initialise DS3231; NTP-sync if time is invalid; halt if the RTC is missing or cannot be set |
| `[2] Fuel gauge` | Read SoC/voltage; on ≤ 3.600 V send a low-battery email and enter forever-sleep |
| `[3] SD card` | Mount SD on the custom SPI bus and create the folder/CSV structure |
| `[4] Scheduler` | Handle wake-from-night (Good-morning email) or go to night sleep |
| `[5] Boot counter` | Use RTC-RAM copy, or restore from `/BootCount/count.txt` after a power loss |
| `[6] Load-cell offset` | Use RTC-RAM copy, or restore from `/LoadCell/offset.txt` |
| `[7] Battery info` | Print battery status |
| `[8] Scheduled tasks` | Run every task whose interval divides the boot number |
| `[9] Persist` | Increment and save the boot counter |
| `[10] Sleep` | Release SD/SPI, switch MOSFET off, timer deep sleep |

---

## ⏱ Task Scheduling

Tasks are implemented as polymorphic `ScheduledTask` classes. Each task runs when `bootCount % INTERVAL == 0`.

| Task | Interval macro | Default | What it does |
|---|---|---|---|
| `AudioTask` | `AUDIO_INTERVAL` | every **1** boot | Records a 10 s WAV to `/Audio/`; on email boots also writes a copy to `/Transmit/Audio/` |
| `LoadCellTask` | `LC_INTERVAL` | every **2** boots | Reads weight (avg. of 5) and appends to the CSV logs |
| `SHT45Task` | `SHT_INTERVAL` | every **15** boots | High-precision temperature / humidity reading |
| `WiFiEmailTask` | `EMAIL_INTERVAL` | every **2000** boots | Connects Wi-Fi, re-syncs RTC via NTP, emails the transmit buffer |

**Boot #0** is special: only the load cell is tared (no data written), so the first boot after deployment establishes the empty-hive zero point.

With `SLEEP_DURATION = 30 s` plus a ~10 s recording, one cycle takes roughly **40–45 s**, so the defaults give approximately:

| Measurement | Approx. period |
|---|---|
| Audio clip | ~45 s |
| Weight | ~1.5 min |
| Temp / RH | ~11 min |
| Email report | ~1 day of daytime operation |

---

## 🌅 Day / Night Scheduler

`scheduler.cpp` contains a 13-entry table of sunrise/sunset times (1st of each month, plus January of the following year for wrap-around), sourced from Meteogram for the deployment site (**IST, UTC+5:30**). Times for any given date are **linearly interpolated** between the two neighbouring month entries.

* **Daytime** → normal operation.
* **Night** → `night_flag.txt` is set to `1`, a *"Entering Night Sleep"* email is sent and the device deep-sleeps for the exact number of seconds until the next sunrise.
* **First boot after sunrise** → the flag is read back as `1`, a *"Good Morning"* email is sent and the flag is cleared.

Because the flag lives on the SD card (not RTC RAM), the morning notification still works after a complete power cut.

> Deploying elsewhere? Replace the table in `scheduler.cpp` and update `LOCATION_GMT_OFFSET_SEC` in `config.h`.

---

## 🔋 Power & Battery Management

* **Deep sleep** between cycles via `esp_sleep_enable_timer_wakeup()`.
* **Peripheral power gating**: GPIO 21 drives a MOSFET that powers the sensors/SD; it is switched off and the SD/SPI bus released before sleeping.
* **HX711 power-down** after each reading; I²S driver is de-initialised after each recording; Wi-Fi is turned fully off after use.
* **RTC-RAM caching** (`RTC_DATA_ATTR`) of the boot counter and tare offset avoids SD reads on most wake-ups.
* **Low-battery protection**: if the MAX17043 reports **≤ 3.600 V**, the device emails a *LOW BATTERY* alert and enters *forever sleep* (no wake source). Recharge and reset/power-cycle to resume.
* **Fail-safe halts** (forever sleep) on: missing RTC, un-syncable clock, or SD mount failure — preventing silent logging of bad data.

---

## 💾 Data Storage (SD Card Layout)

Created automatically on first mount:

```
/
├── LoadCell/
│   ├── data.csv            # permanent weight log
│   └── offset.txt          # HX711 tare offset
├── SHT45/
│   └── data.csv            # permanent temperature / humidity log
├── Audio/
│   └── YYYYMMDD_HHMMSS.wav # permanent audio archive
├── Transmit/               # "outbox" — cleared only after a successful email
│   ├── lc_tx.csv
│   ├── sht_tx.csv
│   └── Audio/
│       └── YYYYMMDD_HHMMSS.wav
└── BootCount/
    ├── count.txt           # boot counter (survives power loss)
    └── night_flag.txt      # 0 = normal, 1 = woke from night sleep
```

Duplicate WAV names (same second) receive a `_001`, `_002`, … suffix.

---

## 📄 Data Formats

**`/LoadCell/data.csv`**
```csv
Timestamp,Weight_g
2026-05-14 10:32:05,15234.57
```

**`/SHT45/data.csv`**
```csv
Timestamp,Temperature_C,Humidity_pct
2026-05-14 10:41:50,34.12,61.37
```

**WAV audio**

| Property | Value |
|---|---|
| Container | RIFF/WAVE, PCM (format 1) |
| Sample rate | 16 000 Hz |
| Bit depth | 24-bit signed, little-endian |
| Channels | 1 (mono) |
| Duration | 10 s (`RECORD_TIME`) |
| Size | 480 044 bytes (480 000 data + 44 header) |
| Gain | ×5 digital gain, hard-clipped to the 24-bit range |

---

## 📧 Email Reporting

All emails are sent from `AUTHOR_EMAIL` to `RECIPIENT_EMAIL` through Gmail SMTP (SSL, port 465) using the **ESP Mail Client** library.

| Email | Trigger | Contents |
|---|---|---|
| **Beehive Sensor + Audio Data** | Every `EMAIL_INTERVAL` boots | Battery %, voltage; attachments `LoadCell_TX.csv`, `SHT45_TX.csv`, up to 10 WAV files |
| **Entering Night Sleep** | Sunset reached | Battery status, "will wake at next sunrise" |
| **Good Morning! (Waking Up)** | First boot after night sleep | Battery status, monitoring resumed |
| **LOW BATTERY** | Voltage ≤ 3.600 V | Battery status, device halted until recharged |

The `/Transmit` buffer is deleted **only if the data email is confirmed sent**, so no data is lost if Wi-Fi or SMTP fails — it is retried on the next email cycle.

---

## 🧩 Firmware Modules

| File | Responsibility |
|---|---|
| [`HiveSense_Firmware.ino`](HiveSense_Firmware/HiveSense_Firmware.ino) | Boot sequence, RTC-RAM state, `ScheduledTask` classes (Audio, LoadCell, SHT45, WiFiEmail) |
| [`config.h`](HiveSense_Firmware/config.h) | Pins, calibration, intervals, audio parameters, Wi-Fi/SMTP credentials, timezone |
| [`audio.cpp/.h`](HiveSense_Firmware/audio.cpp) | ICS43434 I²S driver (ESP-IDF `i2s_std`), DMA flush, 32→24-bit sample extraction |
| [`sd_card.cpp/.h`](HiveSense_Firmware/sd_card.cpp) | SD mount & folder layout, CSV writers, WAV header/recording, transmit-buffer cleanup, night-flag persistence |
| [`loadcell.cpp/.h`](HiveSense_Firmware/loadcell.cpp) | HX711 init, tare/offset persistence, weight read, power-down |
| [`temp_hum.cpp/.h`](HiveSense_Firmware/temp_hum.cpp) | `T_S_sensor` wrapper around the Sensirion SHT4x driver |
| [`rtc_config.cpp/.h`](HiveSense_Firmware/rtc_config.cpp) | DS3231 init, timestamp formatting, validity check, NTP sync, deep-sleep / forever-sleep helpers |
| [`scheduler.cpp/.h`](HiveSense_Firmware/scheduler.cpp) | Sunrise/sunset table + interpolation, night-sleep / wake-up logic |
| [`transmission.cpp/.h`](HiveSense_Firmware/transmission.cpp) | SMTP emails: data report, night, wake-up, low-battery |
| [`file.cpp/.h`](HiveSense_Firmware/file.cpp) | Boot-counter read/write on SD |

---

## 🛠 Configuration

Edit [`HiveSense_Firmware/config.h`](HiveSense_Firmware/config.h) before flashing.

### 1. Credentials (required)

```cpp
#define WIFI_SSID        "YOUR_WIFI_SSID"
#define WIFI_PASS        "YOUR_WIFI_PASSWORD"

#define AUTHOR_EMAIL     "your_sender@gmail.com"
#define AUTHOR_PASSWORD  "xxxx xxxx xxxx xxxx"   // Gmail App Password
#define RECIPIENT_EMAIL  "your_recipient@gmail.com"
```

* `AUTHOR_PASSWORD` must be a **Gmail App Password** (Google Account → Security → 2-Step Verification → *App passwords*), not your normal password.
* ⚠️ **Never commit real credentials.** Keep your filled-in `config.h` local.

### 2. Tunable parameters

| Macro | Default | Meaning |
|---|---|---|
| `SLEEP_DURATION` | `30` | Seconds of deep sleep between daytime cycles |
| `AUDIO_INTERVAL` | `1` | Record audio every N boots |
| `LC_INTERVAL` | `2` | Weigh every N boots |
| `SHT_INTERVAL` | `15` | Read SHT45 every N boots |
| `EMAIL_INTERVAL` | `2000` | Email report every N boots |
| `RECORD_TIME` | `10` | Seconds per audio clip |
| `SAMPLE_RATE` | `16000` | Audio sample rate (Hz) |
| `CALIBRATION_FACTOR` | `260.03` | HX711 counts per gram for your load cell |
| `LOCATION_GMT_OFFSET_SEC` | `19800` | Time-zone offset for NTP (IST = +5:30) |

### 3. Load-cell calibration

1. Deploy with an **empty** platform — boot #0 tares automatically and stores the offset in `/LoadCell/offset.txt`.
2. Place a known reference mass and compare the logged weight.
3. Adjust `CALIBRATION_FACTOR` (`new = old × logged / actual`) and re-flash.
4. To force a re-tare, delete `/LoadCell/offset.txt` from the SD card **and** power-cycle the board.

---

## 🚀 Building & Flashing

### Requirements

* **Arduino IDE 2.x** or **arduino-cli**
* **ESP32 Arduino core 3.x** (by Espressif) — the audio driver uses the new `driver/i2s_std.h` API introduced in core 3.0. Tested with **3.3.0**.

### Libraries (Library Manager)

| Library | Header | Used for |
|---|---|---|
| **HX711** by Bogdan Necula (bogde) | `HX711.h` | Load cell |
| **RTClib** by Adafruit | `RTClib.h` | DS3231 |
| **Sensirion I2C SHT4x** (+ Sensirion Core) | `SensirionI2cSht4x.h` | SHT45 |
| **ESP Mail Client** by Mobizt | `ESP_Mail_Client.h` | SMTP email |
| **SparkFun MAX1704x Fuel Gauge** | `SparkFun_MAX1704x_Fuel_Gauge_Arduino_Library.h` | Battery gauge |

`WiFi`, `SD`, `SPI`, `FS` and `Wire` are bundled with the ESP32 core.

### Arduino IDE

1. Open `HiveSense_Firmware/HiveSense_Firmware.ino`.
2. **Tools → Board** → your ESP32-S3 board (e.g. *ESP32S3 Dev Module*).
3. **Tools → Partition Scheme** → choose a scheme with a larger app partition (e.g. *Huge APP (3MB No OTA)* or *8M/16M with spiffs*). The firmware is ≈1.28 MB, which is **97 %** of the default 1.2 MB app slot.
4. Fill in credentials in `config.h`.
5. Upload, then open the Serial Monitor at **115200 baud**.

### arduino-cli

```bash
arduino-cli core install esp32:esp32
arduino-cli lib install "HX711" "RTClib" "Sensirion I2C SHT4x" "ESP Mail Client" "SparkFun MAX1704x Fuel Gauge Arduino Library"
arduino-cli compile --fqbn esp32:esp32:esp32s3:PartitionScheme=huge_app HiveSense_Firmware
arduino-cli upload  --fqbn esp32:esp32:esp32s3:PartitionScheme=huge_app -p <PORT> HiveSense_Firmware
```

### First deployment checklist

- [ ] microSD card formatted **FAT32**
- [ ] DS3231 coin cell fitted
- [ ] Wi-Fi reachable at the hive (needed for first clock sync and email)
- [ ] Load-cell platform **empty** on the very first boot (tare)
- [ ] Battery charged above 3.6 V

---

## 🖥 Serial Monitor Output

```
    BEEHIVE MONITOR  (Integrated)
[1] RTC...
DS3231 OK
Time: 2026-05-14 10:32:00
[2] Fuel gauge...
Battery: 87.4% / 4.012V
[3] SD card...
[SD] Init OK
[4] Scheduler check...
Daytime - continuing.
[SCHED] Active window (interpolated): 06:01 – 18:36
[5] Boot counter...
Boot #42
...
[8] Running scheduled tasks...
>> AudioTask
[REC] Recording...
>> LoadCellTask
   Weight: 15234.57 g
[9] Next boot #43 written to SD and RTC RAM.
[10] Entering deep sleep...
```

---

## 🩺 Troubleshooting

| Symptom | Likely cause / fix |
|---|---|
| `ERR: DS3231 not found` then silence | Check I²C wiring/power to the RTC; the board halts on purpose |
| `ERR: Clock sync failed` | RTC lost time and Wi-Fi/NTP unavailable — check credentials and coverage, then reset |
| `[SD] ERR: SD.begin() failed` | Card not FAT32, loose wiring, or MOSFET rail not powering the SD module |
| Weight drifts or is negative | Re-tare (delete `offset.txt`), check load-cell wiring, recalibrate `CALIBRATION_FACTOR` |
| `SHT45 read invalid` | Check I²C wiring; SHT45 address must be 0x44 |
| WAV files silent or very quiet | Verify mic `L/R` pin selects the left channel and I²S pins match `config.h` |
| `SMTP connect failed` | Use a Gmail **App Password**; port 465 must not be blocked |
| Board never wakes | Battery ≤ 3.6 V triggered forever-sleep — recharge and reset |

---

## 📁 Repository Structure

```
HoneyBee_Project/
├── HiveSense_Firmware/        ★ current production firmware (ESP32-S3)
│   ├── HiveSense_Firmware.ino
│   ├── config.h
│   ├── audio.cpp / audio.h
│   ├── sd_card.cpp / sd_card.h
│   ├── loadcell.cpp / loadcell.h
│   ├── temp_hum.cpp / temp_hum.h
│   ├── rtc_config.cpp / rtc_config.h
│   ├── scheduler.cpp / scheduler.h
│   ├── transmission.cpp / transmission.h
│   └── file.cpp / file.h
├── docs/
│   └── HoneyBee_System_Flowchart.xlsx   # system / function flowchart
├── Audio-ICS43434/            legacy: standalone 16-bit mic-to-SD test sketch
├── debugger/                  legacy: earlier ESP32 prototype (HX711_ADC, Adafruit SHT4x)
├── LICENSE
└── README.md
```

---

## 🧭 Known Limitations & Roadmap

**Current limitations**

* Sunrise/sunset table is hard-coded for one site (India, IST).
* A maximum of 10 WAV attachments per email; Gmail's 25 MB attachment limit applies.
* Credentials are compile-time constants in `config.h`.
* After a low-battery shutdown the device needs a manual reset once recharged.

**Possible future work**

* Move credentials to a git-ignored `secrets.h` or NVS provisioning portal.
* Compute sunrise/sunset astronomically from latitude/longitude.
* On-device audio features (FFT band energy, queen-piping / swarm detection).
* Upload to cloud storage / MQTT / InfluxDB instead of email.
* Multiple SHT45 sensors (brood box, super, ambient) via an I²C multiplexer.
* Solar-charge telemetry and adaptive sampling based on state of charge.

---

## 📜 License

Released under the [MIT License](LICENSE).
