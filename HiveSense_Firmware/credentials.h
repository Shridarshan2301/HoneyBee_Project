// =============================================================================
//  credentials.h – runtime credentials stored in ESP32 NVS (flash).
//
//  Why: OTA firmware images are built by CI and published publicly, so they
//  must NOT contain secrets. Instead, the first USB flash (built locally with
//  your secrets.h) copies the values into NVS; every later boot — including
//  after an OTA update built with placeholders — reads them back from NVS.
//
//  Rule: a compile-time value is written to NVS only if it is not one of the
//  placeholder values from secrets_example.h, so a CI image never overwrites
//  real credentials.
// =============================================================================
#ifndef CREDENTIALS_H
#define CREDENTIALS_H

#include <Arduino.h>

struct Credentials {
    String wifiSsid;
    String wifiPass;
    String smtpUser;      // AUTHOR_EMAIL
    String smtpPass;      // AUTHOR_PASSWORD (Gmail app password)
    String recipient;     // RECIPIENT_EMAIL
    String cloudUrl;
    String cloudApiKey;
};

extern Credentials g_cred;

// Loads credentials (provisioning NVS from secrets.h when appropriate).
void credentials_load();

// True if Wi-Fi credentials are present (not placeholders).
bool credentials_haveWifi();

#endif // CREDENTIALS_H
