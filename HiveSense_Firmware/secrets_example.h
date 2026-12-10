// =============================================================================
//  secrets_example.h  –  TEMPLATE. Copy this file to "secrets.h" and fill in
//  your real values. secrets.h is listed in .gitignore and is never committed.
//  If secrets.h is missing, the firmware still compiles using these
//  placeholders (useful for CI), but Wi-Fi / email / cloud will not work.
// =============================================================================
#ifndef SECRETS_H
#define SECRETS_H

// ── Wi-Fi ────────────────────────────────────────────────────────────────────
#define WIFI_SSID        "YOUR_WIFI_SSID"
#define WIFI_PASS        "YOUR_WIFI_PASSWORD"

// ── Email (Gmail SMTP) ───────────────────────────────────────────────────────
// AUTHOR_PASSWORD must be a Gmail *App Password*
// (Google Account → Security → 2-Step Verification → App passwords).
#define AUTHOR_EMAIL     "your_sender@gmail.com"
#define AUTHOR_PASSWORD  "xxxx xxxx xxxx xxxx"
#define RECIPIENT_EMAIL  "your_recipient@gmail.com"

// ── Cloud upload (HTTPS POST, NDJSON) ────────────────────────────────────────
// Any HTTPS endpoint that accepts a POST body works (your own server,
// a webhook, Google Apps Script, Node-RED, InfluxDB-compatible gateway, …).
#define CLOUD_URL        "https://example.com/api/hive/ingest"
#define CLOUD_API_KEY    "change-me"      // sent as header  X-API-Key

// ── OTA firmware update (HTTPS pull) ─────────────────────────────────────────
// VERSION_URL must return a plain-text version string, e.g. "2.1.0".
// If it differs from FW_VERSION, the device downloads BIN_URL and reboots.
// The GitHub Actions release workflow publishes both files on every tag:
#define OTA_VERSION_URL  "https://github.com/<user>/<repo>/releases/latest/download/version.txt"
#define OTA_BIN_URL      "https://github.com/<user>/<repo>/releases/latest/download/HiveSense_Firmware.bin"

// ── TLS ──────────────────────────────────────────────────────────────────────
// Optional PEM root CA for CLOUD_URL / OTA URLs. Leave as nullptr to skip
// certificate validation (encrypted but NOT authenticated – fine for testing,
// set a real root CA for production deployments).
#define TLS_ROOT_CA      nullptr

#endif // SECRETS_H
