# Changelog

All notable changes to HiveSense are documented here. The project follows [Semantic Versioning](https://semver.org/).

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
