/*
 * ota.h – HTTPS pull updates from GitHub Releases, with bootloader rollback.
 *
 * A new image boots in "pending verify" state. It is marked valid only when it
 * reaches a controlled deep sleep (power_deep_sleep). If it crashes or the
 * watchdog fires first, the bootloader rolls back to the previous image.
 */
#pragma once

#include <stdbool.h>

/* Checks version.txt; downloads, verifies and reboots into a newer image.
 * Returns only if no update was installed. Requires Wi-Fi. */
void ota_check_and_update(void);

/* Confirms the running image (cancels rollback). Safe to call every cycle. */
void ota_mark_valid(void);

const char *ota_running_version(void);
