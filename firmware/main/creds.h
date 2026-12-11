/*
 * creds.h – credentials kept in NVS flash.
 *
 * A value set at build time (secrets.defaults → sdkconfig) is copied into NVS
 * the first time it is seen. A firmware image built without secrets (e.g. a
 * public release binary) only contains placeholders, so the values already
 * in NVS are kept: re-flashing such an image never wipes the Wi-Fi password.
 */
#pragma once

#include <stdbool.h>

typedef struct {
    char wifi_ssid[33];
    char wifi_pass[65];
    char drive_url[160];
    char drive_token[65];
    char smtp_user[65];
    char smtp_pass[65];
    char mail_to[65];
} hs_creds_t;

extern hs_creds_t g_creds;

void creds_load(void);           /* requires nvs_flash_init() */
bool creds_have_wifi(void);
bool creds_have_drive(void);
bool creds_have_smtp(void);
bool creds_is_placeholder(const char *v);
