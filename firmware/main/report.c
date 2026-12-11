#include "report.h"
#include "drive.h"
#include "mailer.h"
#include "storage.h"
#include "creds.h"
#include "net.h"
#include "wdt.h"
#include "hs_config.h"

#include <stdio.h>
#include <string.h>
#include <dirent.h>
#include "esp_log.h"

static const char *TAG __attribute__((unused)) = "report";

typedef struct { const char *path; const char *name; const char *kind; } queued_t;

static const queued_t CSV_QUEUE[] __attribute__((unused)) = {
    { HS_TX_LC,       "loadcell.csv", "csv" },
    { HS_TX_SHT,      "climate.csv",  "csv" },
    { HS_TX_BATT,     "battery.csv",  "csv" },
    { HS_TX_FEATURES, "audio_features.csv", "csv" },
    { HS_TX_EVENTS,   "events.log",   "log" },
};
#define N_CSV (sizeof(CSV_QUEUE) / sizeof(CSV_QUEUE[0]))

#if CONFIG_HS_UPLOAD_DRIVE
static bool upload_csvs(void)
{
    for (size_t i = 0; i < N_CSV; i++) {
        if (storage_file_size(CSV_QUEUE[i].path) <= 0) continue;
        if (drive_upload_file(CSV_QUEUE[i].path, CSV_QUEUE[i].name, CSV_QUEUE[i].kind) != ESP_OK) {
            return false;
        }
        remove(CSV_QUEUE[i].path);
    }
    return true;
}

static int upload_clips(void)
{
    DIR *d = opendir(HS_DIR_TX_AUDIO);
    if (!d) return 0;
    int sent = 0;
    struct dirent *e;
    char path[300];
    while (sent < CONFIG_HS_MAX_CLIPS_PER_CYCLE && (e = readdir(d)) != NULL) {
        if (!strstr(e->d_name, ".wav") && !strstr(e->d_name, ".WAV")) continue;
        snprintf(path, sizeof(path), HS_DIR_TX_AUDIO "/%s", e->d_name);
        if (drive_upload_file(path, e->d_name, "audio") != ESP_OK) break;
        remove(path);
        sent++;
        wdt_feed();
    }
    closedir(d);
    return sent;
}
#endif

#if CONFIG_HS_EMAIL_DATA
static void email_csvs(void)
{
    const char *files[N_CSV];
    int n = 0;
    for (size_t i = 0; i < N_CSV; i++) {
        if (storage_file_size(CSV_QUEUE[i].path) > 0) files[n++] = CSV_QUEUE[i].path;
    }
    if (n == 0) return;

    char body[160];
    snprintf(body, sizeof(body), "Queued HiveSense data from %s is attached (%d files).",
             CONFIG_HS_DEVICE_ID, n);
    const bool sent = mailer_send("Hive data", body, files, n) == ESP_OK;

#if !CONFIG_HS_UPLOAD_DRIVE
    if (sent) for (int i = 0; i < n; i++) remove(files[i]);
#endif
    storage_log_event("data email %s", sent ? "sent" : "failed");
}
#endif

void report_upload_cycle(void)
{
#if CONFIG_HS_EMAIL_DATA
    if (creds_have_smtp()) email_csvs();
#endif
#if CONFIG_HS_UPLOAD_DRIVE
    if (!creds_have_drive()) { ESP_LOGW(TAG, "Drive upload enabled but not configured"); return; }
    const bool csv_ok = upload_csvs();
    const int clips = csv_ok ? upload_clips() : 0;
    ESP_LOGI(TAG, "Drive: CSV %s, %d clip(s)", csv_ok ? "ok" : "failed", clips);
    if (!csv_ok) storage_log_event("Drive upload failed, data kept in queue");
#endif
}

bool report_status(status_kind_t kind, const char *detail)
{
#if CONFIG_HS_STATUS_EMAILS
    if (!creds_have_smtp() || !creds_have_wifi()) return false;

    const char *subject = "Status";
    const char *text = "";
    switch (kind) {
    case STATUS_NIGHT:
        subject = "Night sleep";
        text = "Sunset reached. The node is sleeping until sunrise.";
        break;
    case STATUS_MORNING:
        subject = "Good morning";
        text = "Sunrise reached. Logging has resumed.";
        break;
    case STATUS_LOW_BATTERY:
        subject = "LOW BATTERY";
        text = "Battery at or below the cut-off. Logging is paused; the node re-checks "
               "periodically and resumes automatically once the battery recovers.";
        break;
    case STATUS_BATTERY_OK:
        subject = "Battery recovered";
        text = "Battery is above the resume threshold. Logging has resumed.";
        break;
    }

    char body[512];
    snprintf(body, sizeof(body), "%s\r\n\r\n%s\r\n", text, detail ? detail : "");

    const bool was_up = net_is_up();
    bool ok = (was_up || net_connect()) && mailer_send(subject, body, NULL, 0) == ESP_OK;
    if (!was_up) net_off();
    return ok;
#else
    (void)kind; (void)detail;
    return false;
#endif
}
