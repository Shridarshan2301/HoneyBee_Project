#include "net.h"
#include "sd_card.h"
#include "watchdog.h"
#include "audio_features.h"
#include "credentials.h"
#include <math.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <HTTPUpdate.h>

// Last OTA version attempted (survives deep sleep and software reset) so a
// broken release can never cause an endless update loop.
RTC_DATA_ATTR static char s_otaAttempted[16] = "";

// ── Wi-Fi ─────────────────────────────────────────────────────────────────────
bool wifi_connect() {
    if (WiFi.status() == WL_CONNECTED) return true;

    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    if (!credentials_haveWifi()) {
        Serial.println("[NET] No Wi-Fi credentials configured (see secrets_example.h)");
        return false;
    }
    WiFi.begin(g_cred.wifiSsid.c_str(), g_cred.wifiPass.c_str());

    Serial.print("[NET] Connecting WiFi");
    unsigned long t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < WIFI_TIMEOUT_MS) {
        delay(500);
        Serial.print(".");
        wdt_feed();
    }
    Serial.println();

    if (WiFi.status() == WL_CONNECTED) {
        Serial.printf("[NET] Connected  IP %s  RSSI %d dBm\n",
                      WiFi.localIP().toString().c_str(), WiFi.RSSI());
        return true;
    }
    Serial.println("[NET] WiFi connect FAILED");
    return false;
}

void wifi_off() {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
}

static void setupTls(WiFiClientSecure& client) {
    const char* ca = TLS_ROOT_CA;
    if (ca) client.setCACert(ca);
    else    client.setInsecure();     // encrypted, but server not authenticated
    client.setTimeout(HTTP_TIMEOUT_MS / 1000);
}

// ── JSON record ───────────────────────────────────────────────────────────────
static int appendNum(char* out, size_t size, int n, const char* key, float v, int decimals) {
    if (n < 0 || (size_t)n >= size) return n;
    if (isnan(v)) return n + snprintf(out + n, size - n, ",\"%s\":null", key);
    return n + snprintf(out + n, size - n, ",\"%s\":%.*f", key, decimals, v);
}

void build_record_json(char* out, size_t outSize,
                       const char* timestamp, size_t bootCount,
                       float weight_g, float temp_c, float rh_pct,
                       float batt_soc, float batt_v,
                       const AudioFeatures* af, const char* resetReason) {
    int n = snprintf(out, outSize,
                     "{\"device\":\"%s\",\"fw\":\"%s\",\"ts\":\"%s\",\"boot\":%u",
                     DEVICE_ID, FW_VERSION, timestamp, (unsigned)bootCount);
    n = appendNum(out, outSize, n, "weight_g", weight_g, 2);
    n = appendNum(out, outSize, n, "temp_c",   temp_c,   2);
    n = appendNum(out, outSize, n, "rh_pct",   rh_pct,   2);
    n = appendNum(out, outSize, n, "batt_soc", batt_soc, 1);
    n = appendNum(out, outSize, n, "batt_v",   batt_v,   3);

    if (n > 0 && (size_t)n < outSize) {
        if (af && af->valid) {
            n += snprintf(out + n, outSize - n,
                          ",\"audio\":{\"rms_dbfs\":%.2f,\"peak_hz\":%.1f,\"centroid_hz\":%.1f,\"bands\":[",
                          af->rms_dbfs, af->peak_hz, af->centroid_hz);
            for (int b = 0; b < AF_NUM_BANDS && (size_t)n < outSize; b++) {
                n += snprintf(out + n, outSize - n, "%s%.4f", b ? "," : "", af->band_frac[b]);
            }
            if ((size_t)n < outSize) n += snprintf(out + n, outSize - n, "]}");
        } else {
            n += snprintf(out + n, outSize - n, ",\"audio\":null");
        }
    }
    if (n > 0 && (size_t)n < outSize && resetReason) {
        n += snprintf(out + n, outSize - n, ",\"reset\":\"%s\"", resetReason);
    }
    if (n > 0 && (size_t)n < outSize) snprintf(out + n, outSize - n, "}");
}

// ── Cloud upload ──────────────────────────────────────────────────────────────
bool cloud_upload_outbox() {
    if (!SD.exists(CLOUD_TX_PATH)) {
        Serial.println("[CLOUD] Outbox empty - nothing to send.");
        return true;
    }
    File f = SD.open(CLOUD_TX_PATH, FILE_READ);
    if (!f) { Serial.println("[CLOUD] ERR: cannot open outbox"); return false; }
    const size_t size = f.size();
    if (size == 0) { f.close(); cloudOutbox_clear(); return true; }

    WiFiClientSecure client;
    setupTls(client);
    HTTPClient http;
    http.setTimeout(HTTP_TIMEOUT_MS);
    if (!http.begin(client, g_cred.cloudUrl)) {
        Serial.println("[CLOUD] ERR: bad URL");
        f.close();
        return false;
    }
    http.addHeader("Content-Type", "application/x-ndjson");
    http.addHeader("X-API-Key", g_cred.cloudApiKey);
    http.addHeader("X-Device-Id", DEVICE_ID);

    Serial.printf("[CLOUD] POST %u bytes -> %s\n", (unsigned)size, g_cred.cloudUrl.c_str());
    wdt_feed();
    int code = http.sendRequest("POST", &f, size);
    f.close();
    http.end();
    wdt_feed();

    if (code >= 200 && code < 300) {
        Serial.printf("[CLOUD] OK (HTTP %d)\n", code);
        cloudOutbox_clear();
        return true;
    }
    Serial.printf("[CLOUD] FAILED (HTTP %d: %s) - outbox kept\n",
                  code, HTTPClient::errorToString(code).c_str());
    char detail[48];
    snprintf(detail, sizeof(detail), "http %d", code);
    logEvent("CLOUD_FAIL", detail);
    return false;
}

// ── OTA ───────────────────────────────────────────────────────────────────────
// Parses "a.b.c" (leading 'v' allowed) into a comparable integer.
static long versionNumber(const char* s) {
    if (*s == 'v' || *s == 'V') s++;
    int a = 0, b = 0, c = 0;
    if (sscanf(s, "%d.%d.%d", &a, &b, &c) < 1) return -1;
    return (long)a * 1000000L + (long)b * 1000L + c;
}

bool ota_check_and_update() {
    WiFiClientSecure client;
    setupTls(client);
    HTTPClient http;
    http.setTimeout(HTTP_TIMEOUT_MS);
    http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);   // GitHub release URLs redirect
    if (!http.begin(client, OTA_VERSION_URL)) return false;

    int code = http.GET();
    if (code != 200) {
        Serial.printf("[OTA] Version check failed (HTTP %d)\n", code);
        http.end();
        return false;
    }
    String remote = http.getString();
    http.end();
    remote.trim();

    const long rv = versionNumber(remote.c_str());
    const long lv = versionNumber(FW_VERSION);
    Serial.printf("[OTA] Running %s, latest %s\n", FW_VERSION, remote.c_str());

    if (rv <= lv || rv < 0) { Serial.println("[OTA] Up to date."); return true; }
    if (remote.equals(s_otaAttempted)) {
        Serial.println("[OTA] This version already failed once - skipping.");
        return false;
    }
    strncpy(s_otaAttempted, remote.c_str(), sizeof(s_otaAttempted) - 1);
    s_otaAttempted[sizeof(s_otaAttempted) - 1] = '\0';

    char detail[48];
    snprintf(detail, sizeof(detail), "%s -> %s", FW_VERSION, remote.c_str());
    logEvent("OTA_START", detail);

    WiFiClientSecure binClient;
    setupTls(binClient);
    httpUpdate.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
    httpUpdate.rebootOnUpdate(true);
    httpUpdate.onProgress([](int cur, int total) {
        static int lastPct = -10;
        wdt_feed();
        int pct = total > 0 ? (cur * 100) / total : 0;
        if (pct >= lastPct + 10) { Serial.printf("[OTA] %d%%\n", pct); lastPct = pct; }
    });

    t_httpUpdate_return ret = httpUpdate.update(binClient, OTA_BIN_URL);
    // Only reached on failure (success reboots)
    Serial.printf("[OTA] FAILED: %s\n", httpUpdate.getLastErrorString().c_str());
    logEvent("OTA_FAIL", httpUpdate.getLastErrorString().c_str());
    return ret == HTTP_UPDATE_NO_UPDATES;
}
