# Changelog

All notable changes to HiveSense are documented here. The project follows [Semantic Versioning](https://semver.org/).

## [3.1.0] – 2026-12-11

### Removed
- **Over-the-air (OTA) updates**, to keep radio time and battery use to the minimum: `ota.c`, the
  `CONFIG_HS_OTA*` options, bootloader rollback and the `version.txt` release asset. Firmware is
  updated over USB (`idf.py flash`).

### Changed
- Partition table: a single 3.9 MB `factory` application partition instead of two OTA slots.
- Releases now publish `hivesense.bin`, `bootloader.bin` and `partition-table.bin` for USB flashing.
- Host tests: 47 checks (the version-compare tests went with OTA).

## [3.0.0] – 2026-12-11

Complete port from the Arduino core to **native ESP-IDF v5.5**. The Arduino
firmware (`HiveSense_Firmware/`) is removed; it remains in the git history.

### Added
- **menuconfig** "HiveSense" menu for every setting: schedule, pins, features, location, power thresholds.
- **Own drivers** for SHT45 (CRC-checked), MAX17043, DS3231, HX711 and the I²S microphone; no third-party libraries.
- **Google Drive + Sheets delivery** through an Apps Script receiver (`tools/drive_upload.gs`). Files are sent one per request and removed from the queue only after the script confirms them.
- **Sensor rail held LOW through deep sleep** (GPIO hold), so the MOSFET gate cannot float and leak current.
- **Clock fallback**: DS3231 oscillator-stop flag is checked; without a trusted RTC the ESP32 internal clock is used, then NTP. The DS3231 now keeps UTC and is repaired automatically.
- **Optional sensors**: each sensor is detected at boot and skipped if absent.
- **Status-email switch** (`CONFIG_HS_STATUS_EMAILS`) and a battery-recovered notice.
- **OTA rollback**: new images are confirmed only after reaching a controlled sleep; otherwise the bootloader reverts.
- **Battery log** `/Battery/data.csv`.
- Unit tests extended to 53 checks (night window, back-off, battery latch, scheduling, versions, CRC).
- Field-trial photo and results in the README.

### Changed
- Host tests are now C (`tests/test_host.c`); CI builds three ESP-IDF variants with `espressif/esp-idf-ci-action`.
- Firmware version comes from `PROJECT_VER` in `firmware/CMakeLists.txt`.
- Credentials: `firmware/secrets.defaults` (git-ignored) instead of `secrets.h`; still stored in NVS.

### Removed
- Arduino firmware and NDJSON cloud endpoint (replaced by the Drive receiver).

## [2.0.0] – 2026-12-11

### Added
- **Hardware task watchdog** (`watchdog.cpp`) with reset-reason reporting; long operations feed it.
- **Exponential back-off retry** for RTC, clock-sync and SD faults (2 min → 60 min) instead of permanent sleep.
- **Event log** `/System/events.log` for abnormal resets, sensor / Wi-Fi / email / cloud failures and OTA.
- **On-device audio features** (`audio_features.cpp`): RMS dBFS, dominant frequency, spectral centroid and six band energies via 512-point FFT; logged to `/Audio/features.csv` and attached to email.
- **Computed sunrise/sunset** (`suncalc.cpp`) from `SITE_LATITUDE` / `SITE_LONGITUDE`, including polar day/night handling.
- **HTTPS cloud upload** of NDJSON records with an SD outbox cleared only on HTTP 2xx (`ENABLE_CLOUD_UPLOAD`).
- **OTA firmware updates** from GitHub Releases with version check and loop protection (`ENABLE_OTA`). Requires the *Minimal SPIFFS (1.9MB APP with OTA)* partition scheme.
- **NVS-backed credentials** (`credentials.cpp`) so public OTA images never contain secrets.
- `secrets_example.h` template; `secrets.h` is git-ignored.
- `FW_VERSION`, `DEVICE_ID` and feature switches in `config.h` (overridable with `-D`).
- Host unit tests (`tests/test_host.cpp`) and GitHub Actions CI: tests, three firmware build variants, tagged releases.

### Changed
- Low-battery handling: one alert email, hourly re-check and **automatic resume** above 3.70 V (hysteresis) instead of permanent sleep.
- I²S reads are bounded by a 1 s timeout; a dead microphone aborts the clip and the WAV header is patched to the real length.
- Night sleep now targets *tomorrow's* sunrise, powers down peripherals and is capped at 24 h.
- Email code refactored into shared helpers; subjects include the device ID.
- Wi-Fi handling centralised (`net.cpp`); email and cloud share one connection per cycle.

### Removed
- Hard-coded monthly sunrise/sunset table.
- "Sleep forever" fault handling.

## [1.0.0] – 2026-12-08
- Initial public release of the integrated firmware (ICS43434 audio, HX711 load cell, SHT45, DS3231, MAX17043, SD logging, Gmail reports, day/night scheduler).
