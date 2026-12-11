#include "mailer.h"
#include "creds.h"
#include "storage.h"
#include "wdt.h"
#include "hs_config.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "esp_tls.h"
#include "esp_crt_bundle.h"
#include "mbedtls/base64.h"
#include "esp_log.h"

static const char *TAG = "mailer";

#define BOUNDARY  "----HiveSenseBoundary7MA4YWxk"
#define LINE_RAW  57                         /* 57 bytes → 76 base64 chars */

typedef struct { esp_tls_t *tls; char buf[512]; } smtp_t;

static bool tx(smtp_t *s, const char *data, size_t len)
{
    while (len > 0) {
        ssize_t n = esp_tls_conn_write(s->tls, data, len);
        if (n > 0) { data += n; len -= (size_t)n; continue; }
        if (n != ESP_TLS_ERR_SSL_WANT_READ && n != ESP_TLS_ERR_SSL_WANT_WRITE) return false;
    }
    return true;
}

static bool txs(smtp_t *s, const char *str) { return tx(s, str, strlen(str)); }

/* Reads a (possibly multi-line) reply and checks its 3-digit code. */
static bool reply(smtp_t *s, int expect)
{
    size_t used = 0;
    for (;;) {
        ssize_t n = esp_tls_conn_read(s->tls, s->buf + used, sizeof(s->buf) - 1 - used);
        if (n <= 0) {
            if (n == ESP_TLS_ERR_SSL_WANT_READ || n == ESP_TLS_ERR_SSL_WANT_WRITE) continue;
            ESP_LOGE(TAG, "connection closed");
            return false;
        }
        used += (size_t)n;
        s->buf[used] = '\0';

        /* find the last complete line */
        char *end = strrchr(s->buf, '\n');
        if (!end) { if (used >= sizeof(s->buf) - 1) used = 0; continue; }
        char *line = s->buf;
        char *last = s->buf;
        while (line < end) {
            last = line;
            char *nl = strchr(line, '\n');
            if (!nl) break;
            line = nl + 1;
        }
        if (strlen(last) >= 4 && last[3] == ' ') {
            const int code = atoi(last);
            if (code != expect) ESP_LOGE(TAG, "expected %d, got: %.80s", expect, last);
            return code == expect;
        }
        /* multi-line reply still continuing: keep only the unfinished tail */
        const size_t keep = used - (size_t)(end + 1 - s->buf);
        memmove(s->buf, end + 1, keep);
        used = keep;
    }
}

static bool cmd(smtp_t *s, const char *line, int expect)
{
    return txs(s, line) && txs(s, "\r\n") && reply(s, expect);
}

static bool cmd_b64(smtp_t *s, const char *plain, int expect)
{
    unsigned char out[160];
    size_t olen = 0;
    if (mbedtls_base64_encode(out, sizeof(out) - 1, &olen,
                              (const unsigned char *)plain, strlen(plain)) != 0) return false;
    out[olen] = '\0';
    return cmd(s, (const char *)out, expect);
}

static bool send_attachment(smtp_t *s, const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) { ESP_LOGW(TAG, "skip missing %s", path); return true; }

    const char *name = strrchr(path, '/');
    name = name ? name + 1 : path;

    char hdr[300];
    snprintf(hdr, sizeof(hdr),
             "--" BOUNDARY "\r\n"
             "Content-Type: application/octet-stream; name=\"%s\"\r\n"
             "Content-Transfer-Encoding: base64\r\n"
             "Content-Disposition: attachment; filename=\"%s\"\r\n\r\n", name, name);
    bool ok = txs(s, hdr);

    unsigned char raw[LINE_RAW * 16];
    unsigned char enc[LINE_RAW * 16 / 3 * 4 + 64];
    size_t r;
    while (ok && (r = fread(raw, 1, sizeof(raw), f)) > 0) {
        for (size_t off = 0; ok && off < r; off += LINE_RAW) {
            const size_t n = (r - off < LINE_RAW) ? r - off : LINE_RAW;
            size_t olen = 0;
            mbedtls_base64_encode(enc, sizeof(enc) - 2, &olen, raw + off, n);
            enc[olen++] = '\r';
            enc[olen++] = '\n';
            ok = tx(s, (const char *)enc, olen);
        }
        wdt_feed();
    }
    fclose(f);
    return ok;
}

esp_err_t mailer_send(const char *subject, const char *body,
                      const char *const *attachments, int n_attachments)
{
    if (!creds_have_smtp()) return ESP_ERR_INVALID_STATE;

    smtp_t s = { 0 };
    s.tls = esp_tls_init();
    if (!s.tls) return ESP_ERR_NO_MEM;

    esp_tls_cfg_t cfg = {
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = HS_HTTP_TIMEOUT_MS,
    };
    const char *host = CONFIG_HS_SMTP_HOST;
    bool ok = esp_tls_conn_new_sync(host, strlen(host), CONFIG_HS_SMTP_PORT, &cfg, s.tls) == 1;
    if (!ok) ESP_LOGE(TAG, "TLS connect to %s failed", host);
    wdt_feed();

    char line[200];
    ok = ok && reply(&s, 220);
    ok = ok && cmd(&s, "EHLO hivesense", 250);
    ok = ok && cmd(&s, "AUTH LOGIN", 334);
    ok = ok && cmd_b64(&s, g_creds.smtp_user, 334);
    ok = ok && cmd_b64(&s, g_creds.smtp_pass, 235);
    if (ok) { snprintf(line, sizeof(line), "MAIL FROM:<%s>", g_creds.smtp_user); ok = cmd(&s, line, 250); }
    if (ok) { snprintf(line, sizeof(line), "RCPT TO:<%s>", g_creds.mail_to);     ok = cmd(&s, line, 250); }
    ok = ok && cmd(&s, "DATA", 354);
    wdt_feed();

    if (ok) {
        char hdr[512];
        snprintf(hdr, sizeof(hdr),
                 "From: HiveSense %s <%s>\r\n"
                 "To: <%s>\r\n"
                 "Subject: [%s] %s\r\n"
                 "MIME-Version: 1.0\r\n"
                 "Content-Type: multipart/mixed; boundary=\"" BOUNDARY "\"\r\n\r\n"
                 "--" BOUNDARY "\r\n"
                 "Content-Type: text/plain; charset=utf-8\r\n\r\n",
                 CONFIG_HS_DEVICE_ID, g_creds.smtp_user, g_creds.mail_to,
                 CONFIG_HS_DEVICE_ID, subject);
        ok = txs(&s, hdr) && txs(&s, body) && txs(&s, "\r\n");
    }
    for (int i = 0; ok && i < n_attachments; i++) ok = send_attachment(&s, attachments[i]);
    ok = ok && txs(&s, "--" BOUNDARY "--\r\n.\r\n") && reply(&s, 250);
    if (ok) cmd(&s, "QUIT", 221);

    esp_tls_conn_destroy(s.tls);
    wdt_feed();
    ESP_LOGI(TAG, "\"%s\": %s", subject, ok ? "sent" : "FAILED");
    return ok ? ESP_OK : ESP_FAIL;
}
