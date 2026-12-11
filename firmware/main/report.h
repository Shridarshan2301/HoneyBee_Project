/*
 * report.h – delivery policy and status alerts.
 *
 * Upload cycle (Wi-Fi already up):
 *   • Google Drive: each queued CSV/log, then up to N queued WAV clips, one
 *     file per request; a file leaves the queue only after the script
 *     confirms it. The first failure stops the cycle (saves battery).
 *   • Email (optional): queued CSVs as attachments. If Drive upload is
 *     disabled, a sent email is what clears the CSV queue.
 */
#pragma once

#include <stdbool.h>

void report_upload_cycle(void);

typedef enum {
    STATUS_NIGHT,
    STATUS_MORNING,
    STATUS_LOW_BATTERY,
    STATUS_BATTERY_OK,
} status_kind_t;

/* Sends a status email if status emails are enabled (brings Wi-Fi up/down
 * itself when needed). `detail` is appended to the message body. */
bool report_status(status_kind_t kind, const char *detail);
