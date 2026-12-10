#include "credentials.h"
#include "config.h"
#include <Preferences.h>

Credentials g_cred;

static const char* NVS_NS = "hivesense";

static bool isPlaceholder(const char* v) {
    if (!v || !*v) return true;
    static const char* placeholders[] = {
        "YOUR_WIFI_SSID", "YOUR_WIFI_PASSWORD",
        "your_sender@gmail.com", "xxxx xxxx xxxx xxxx", "your_recipient@gmail.com",
        "https://example.com/api/hive/ingest", "change-me",
    };
    for (auto p : placeholders) if (strcmp(v, p) == 0) return true;
    return false;
}

// Compile-time value wins if real (fresh USB flash with secrets.h);
// otherwise keep what is already stored in NVS.
static String resolve(Preferences& prefs, const char* key, const char* compiled) {
    if (!isPlaceholder(compiled)) {
        if (prefs.getString(key, "") != compiled) prefs.putString(key, compiled);
        return String(compiled);
    }
    String stored = prefs.getString(key, "");
    return stored.length() ? stored : String(compiled);
}

void credentials_load() {
    Preferences prefs;
    if (!prefs.begin(NVS_NS, false)) {
        Serial.println("[CRED] WARN: NVS unavailable - using compile-time values");
        g_cred = { WIFI_SSID, WIFI_PASS, AUTHOR_EMAIL, AUTHOR_PASSWORD,
                   RECIPIENT_EMAIL, CLOUD_URL, CLOUD_API_KEY };
        return;
    }
    g_cred.wifiSsid    = resolve(prefs, "ssid",   WIFI_SSID);
    g_cred.wifiPass    = resolve(prefs, "wpass",  WIFI_PASS);
    g_cred.smtpUser    = resolve(prefs, "suser",  AUTHOR_EMAIL);
    g_cred.smtpPass    = resolve(prefs, "spass",  AUTHOR_PASSWORD);
    g_cred.recipient   = resolve(prefs, "rcpt",   RECIPIENT_EMAIL);
    g_cred.cloudUrl    = resolve(prefs, "curl",   CLOUD_URL);
    g_cred.cloudApiKey = resolve(prefs, "ckey",   CLOUD_API_KEY);
    prefs.end();

    Serial.printf("[CRED] Wi-Fi SSID: %s  |  credentials %s\n",
                  g_cred.wifiSsid.c_str(),
                  credentials_haveWifi() ? "OK" : "MISSING (placeholders)");
}

bool credentials_haveWifi() {
    return !isPlaceholder(g_cred.wifiSsid.c_str());
}
