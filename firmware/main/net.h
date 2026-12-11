/*
 * net.h – Wi-Fi station on demand. The radio is only on during upload cycles.
 */
#pragma once

#include <stdbool.h>

bool net_connect(void);          /* uses g_creds; bounded by HS_WIFI_TIMEOUT_MS */
bool net_is_up(void);
void net_off(void);              /* disconnect and stop the radio */
