/*
 * storage.h – microSD (FAT32 over SPI): CSV archive, transmit queue,
 * event log and small persistent values.
 *
 * Every reading is appended to its permanent archive file AND to a matching
 * /Transmit/ queue file. Queue files are deleted only after delivery is
 * confirmed, so nothing is lost if an upload fails.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"

esp_err_t storage_mount(void);
void      storage_unmount(void);
bool      storage_mounted(void);

/* Local time "YYYY-MM-DD HH:MM:SS". */
void storage_timestamp(char *buf, size_t len);

/* Appends one CSV row (no newline) to `path`, writing `header` first if the
 * file is new. */
esp_err_t storage_append_row(const char *path, const char *header, const char *row);

/* Appends the row to the archive and to the transmit queue file. */
esp_err_t storage_record(const char *archive, const char *tx, const char *header, const char *row);

/* Timestamped line in /System/events.log (and its transmit copy). */
void storage_log_event(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

bool      storage_read_int(const char *path, int32_t *out);
esp_err_t storage_write_int(const char *path, int32_t value);

bool      storage_exists(const char *path);
long      storage_file_size(const char *path);       /* -1 if missing */
esp_err_t storage_copy(const char *src, const char *dst);
