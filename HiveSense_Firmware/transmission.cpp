#include "transmission.h"
#include "watchdog.h"
#include "credentials.h"
#include "net.h"

SMTPSession smtp;

// Called by ESP Mail Client throughout connect/upload – also keeps the
// watchdog fed while large WAV attachments are being sent.
static void smtpCallback(SMTP_Status status) {
    wdt_feed();
    Serial.println(status.info());
}

static void configureSession(ESP_Mail_Session& session) {
    session.server.host_name  = SMTP_HOST;
    session.server.port       = SMTP_PORT;
    session.login.email       = g_cred.smtpUser.c_str();
    session.login.password    = g_cred.smtpPass.c_str();
    session.login.user_domain = "gmail.com";
}

static void configureMessage(SMTP_Message& message, const char* subject) {
    message.sender.name  = "HiveSense " DEVICE_ID;
    message.sender.email = g_cred.smtpUser.c_str();
    message.subject      = subject;
    message.addRecipient("Keeper", g_cred.recipient.c_str());
}

static String batteryLine(int soc, float voltage, int decimals = 2) {
    if (soc < 0) return "Battery: gauge unavailable\n";
    return "Battery: " + String(soc) + "% / " + String(voltage, decimals) + " V\n";
}

static bool connectAndSend(SMTP_Message& message, const char* tag) {
    smtp.debug(1);
    smtp.callback(smtpCallback);
    ESP_Mail_Session session;
    configureSession(session);

    bool success = false;
    wdt_feed();
    if (!smtp.connect(&session)) {
        Serial.printf("[TX] %s ERR: SMTP connect failed\n", tag);
    } else if (!MailClient.sendMail(&smtp, &message)) {
        Serial.printf("[TX] %s ERR: %s\n", tag, smtp.errorReason().c_str());
    } else {
        Serial.printf("[TX] %s sent OK.\n", tag);
        success = true;
    }
    smtp.closeSession();
    return success;
}

// Short notification email: brings Wi-Fi up and down itself.
static bool sendNotification(const char* tag, const char* subject, const String& body) {
    if (!wifi_connect()) {
        Serial.printf("[TX] %s - WiFi failed, skipping.\n", tag);
        wifi_off();
        return false;
    }
    SMTP_Message message;
    configureMessage(message, subject);
    message.text.content = body.c_str();
    bool ok = connectAndSend(message, tag);
    wifi_off();
    return ok;
}

// ── Data report ───────────────────────────────────────────────────────────────
static SMTP_Attachment* attachCsv(SMTP_Message& message, const char* path, const char* name) {
    if (!SD.exists(path)) {
        Serial.printf("[TX] WARN: %s not found\n", path);
        return nullptr;
    }
    Serial.printf("[TX] Attaching CSV: %s\n", path);
    SMTP_Attachment* att = new SMTP_Attachment();
    att->descr.filename    = name;
    att->descr.mime        = "text/csv";
    att->file.path         = path;
    att->file.storage_type = esp_mail_file_storage_type_sd;
    message.addAttachment(*att);
    return att;
}

bool Send_All_Data_Email(int soc, float voltage) {
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("[TX] ERR: WiFi not connected");
        return false;
    }

    SMTP_Message message;
    configureMessage(message, "HiveSense " DEVICE_ID " - Sensor + Audio Data");

    String body  = "Device: " DEVICE_ID "   Firmware: " FW_VERSION "\n";
           body += batteryLine(soc, voltage);
           body += "Attached: LoadCell CSV, SHT45 CSV, audio-feature CSV and WAV recordings.\n";
    message.text.content = body.c_str();

    SMTP_Attachment* csvAtts[3] = {
        attachCsv(message, LC_TX_PATH,  "LoadCell_TX.csv"),
        attachCsv(message, SHT_TX_PATH, "SHT45_TX.csv"),
        attachCsv(message, AF_TX_PATH,  "AudioFeatures_TX.csv"),
    };

    const int MAX_WAV_ATT = 10;
    SMTP_Attachment* wav_atts[MAX_WAV_ATT];
    char wav_paths[MAX_WAV_ATT][80];
    char wav_names[MAX_WAV_ATT][40];
    int  wav_count = 0;

    File audioDir = SD.open(DIR_AUDIO_TX);
    if (!audioDir || !audioDir.isDirectory()) {
        Serial.println("[TX] WARN: Could not open TX audio dir");
        if (audioDir) audioDir.close();
    } else {
        File entry = audioDir.openNextFile();
        while (entry && wav_count < MAX_WAV_ATT) {
            if (!entry.isDirectory()) {
                const char* rawName = entry.name();
                if (rawName[0] == '/') {
                    strncpy(wav_paths[wav_count], rawName, sizeof(wav_paths[0]) - 1);
                } else {
                    snprintf(wav_paths[wav_count], sizeof(wav_paths[0]),
                             "%s/%s", DIR_AUDIO_TX, rawName);
                }
                wav_paths[wav_count][sizeof(wav_paths[0]) - 1] = '\0';

                const char* slash = strrchr(wav_paths[wav_count], '/');
                strncpy(wav_names[wav_count], slash ? slash + 1 : wav_paths[wav_count],
                        sizeof(wav_names[0]) - 1);
                wav_names[wav_count][sizeof(wav_names[0]) - 1] = '\0';
                entry.close();

                if (SD.exists(wav_paths[wav_count])) {
                    Serial.printf("[TX] Attaching WAV: %s\n", wav_paths[wav_count]);
                    wav_atts[wav_count] = new SMTP_Attachment();
                    wav_atts[wav_count]->descr.filename    = wav_names[wav_count];
                    wav_atts[wav_count]->descr.mime        = "audio/wav";
                    wav_atts[wav_count]->file.path         = wav_paths[wav_count];
                    wav_atts[wav_count]->file.storage_type = esp_mail_file_storage_type_sd;
                    message.addAttachment(*wav_atts[wav_count]);
                    wav_count++;
                }
            } else {
                entry.close();
            }
            entry = audioDir.openNextFile();
        }
        audioDir.close();
    }
    Serial.printf("[TX] Total WAV attachments: %d\n", wav_count);

    bool success = connectAndSend(message, "Data email");

    for (auto a : csvAtts) delete a;
    for (int i = 0; i < wav_count; i++) delete wav_atts[i];

    if (success) clearTxFiles();
    return success;
}

// ── Notifications ─────────────────────────────────────────────────────────────
bool Send_NightSleep_Email(int soc, float voltage) {
    String body  = "The hive monitor " DEVICE_ID " is entering night sleep mode.\n\n";
           body += batteryLine(soc, voltage);
           body += "It will wake at the next computed sunrise.\n";
    return sendNotification("Night email", "HiveSense " DEVICE_ID " - Entering Night Sleep", body);
}

bool Send_LowBattery_Email(int soc, float voltage) {
    String body  = "LOW BATTERY ALERT\n\n";
           body += "The hive monitor " DEVICE_ID " battery is critically low.\n";
           body += batteryLine(soc, voltage, 3);
           body += "Cut-off: " + String(BATT_CUTOFF_V, 3) + " V   Resume: " + String(BATT_RESUME_V, 3) + " V\n\n";
           body += "Monitoring is paused. The device re-checks the battery every "
                 + String(LOW_BATT_RECHECK_SEC / 60) + " min and resumes automatically\n";
           body += "once the voltage rises above the resume level (e.g. after solar charging).\n";
    return sendNotification("Low-batt email", "HiveSense " DEVICE_ID " - LOW BATTERY", body);
}

bool Send_WakeupEmail(int soc, float voltage) {
    String body  = "Good morning!\n\n";
           body += "The hive monitor " DEVICE_ID " has woken from its nightly sleep\n";
           body += "and is resuming daytime monitoring.\n\n";
           body += batteryLine(soc, voltage);
    return sendNotification("Wake-up email", "HiveSense " DEVICE_ID " - Good Morning (Waking Up)", body);
}
