// =============================================================================
//  net.h – Wi-Fi helpers, HTTPS cloud upload and OTA firmware update.
// =============================================================================
#ifndef NET_H
#define NET_H

#include "config.h"

// Connects in station mode; returns true when connected within WIFI_TIMEOUT_MS.
bool wifi_connect();

// Disconnects and powers the radio off.
void wifi_off();

// Builds one NDJSON telemetry record. Pass NAN for values not measured this
// boot and nullptr for features when no audio was analysed.
struct AudioFeatures;
void build_record_json(char* out, size_t outSize,
                       const char* timestamp, size_t bootCount,
                       float weight_g, float temp_c, float rh_pct,
                       float batt_soc, float batt_v,
                       const AudioFeatures* af, const char* resetReason);

// POSTs the SD outbox (/Transmit/cloud_tx.ndjson) to CLOUD_URL.
// The outbox is cleared only on HTTP 2xx. Wi-Fi must be connected.
bool cloud_upload_outbox();

// Checks OTA_VERSION_URL; if it differs from FW_VERSION, flashes OTA_BIN_URL
// and reboots (does not return on success). Wi-Fi must be connected.
bool ota_check_and_update();

#endif // NET_H
