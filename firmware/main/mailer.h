/*
 * mailer.h – minimal SMTP client: implicit TLS (e.g. Gmail :465 with an
 * App Password), AUTH LOGIN, plain-text body and file attachments streamed
 * from the SD card as base64.
 */
#pragma once

#include "esp_err.h"

esp_err_t mailer_send(const char *subject, const char *body,
                      const char *const *attachments, int n_attachments);
