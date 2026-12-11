/*
 * drive.h – upload one file to Google Drive through the Apps Script web app
 * in tools/drive_upload.gs.
 *
 * Request: HTTPS POST, JSON body streamed from the SD card:
 *   {"token":"…","device":"hive-01","kind":"csv|audio|log","name":"…","data":"<base64>"}
 * Delivery is confirmed only when the script answers {"ok":true,…}.
 */
#pragma once

#include "esp_err.h"

esp_err_t drive_upload_file(const char *path, const char *name, const char *kind);
