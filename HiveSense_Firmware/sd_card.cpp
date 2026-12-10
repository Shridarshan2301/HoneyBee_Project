#include "sd_card.h"
#include "audio.h"
#include "rtc_config.h"
#include "watchdog.h"
#include <SD.h>
#include <SPI.h>

// ── Custom SPI instance for SD card ──────────────────────────────────────────
SPIClass spiSD(1);

const char* DIR_LC        = "/LoadCell";
const char* DIR_SHT       = "/SHT45";
const char* DIR_BC        = "/BootCount";
const char* DIR_AUDIO     = "/Audio";
const char* DIR_TX        = "/Transmit";
const char* DIR_AUDIO_TX  = "/Transmit/Audio";

const char* LC_PATH       = "/LoadCell/data.csv";
const char* SHT_PATH      = "/SHT45/data.csv";
const char* LC_TX_PATH    = "/Transmit/lc_tx.csv";
const char* SHT_TX_PATH   = "/Transmit/sht_tx.csv";

const char* DIR_SYSTEM     = "/System";
const char* AF_PATH        = "/Audio/features.csv";
const char* AF_TX_PATH     = "/Transmit/features_tx.csv";
const char* EVENT_LOG_PATH = "/System/events.log";
const char* CLOUD_TX_PATH  = "/Transmit/cloud_tx.ndjson";

static const char* AF_HEADER =
    "Timestamp,File,RMS_dBFS,Peak_Hz,Centroid_Hz,"
    "B100_200,B200_300,B300_400,B400_500,B500_600,B600_1000";

// Night-sleep flag file – lives alongside boot count in /BootCount/
static const char* NIGHT_FLAG_PATH = "/BootCount/night_flag.txt";

static void createIfMissing(const char* path, const char* header) {
    if (!SD.exists(path)) {
        File f = SD.open(path, FILE_WRITE);
        if (f) {
            f.println(header);
            f.flush();
            f.close();
            Serial.print("[SD] Created: "); Serial.println(path);
        } else {
            Serial.print("[SD] ERR create: "); Serial.println(path);
        }
    }
}

static void buildUniqueFilename(const DateTime& dt, const char* dir, char* out, size_t outSize) {
    char base[32];
    snprintf(base, sizeof(base), "%04d%02d%02d_%02d%02d%02d",
             dt.year(), dt.month(), dt.day(),
             dt.hour(), dt.minute(), dt.second());

    snprintf(out, outSize, "%s/%s.wav", dir, base);
    if (!SD.exists(out)) return;

    for (int i = 1; i <= 999; i++) {
        snprintf(out, outSize, "%s/%s_%03d.wav", dir, base, i);
        if (!SD.exists(out)) return;
    }
    snprintf(out, outSize, "%s/%s_999.wav", dir, base);
}

bool Init_SD() {
    pinMode(SD_CS_PIN, OUTPUT);
    digitalWrite(SD_CS_PIN, HIGH);

    spiSD.begin(SD_SCK_PIN, SD_MISO_PIN, SD_MOSI_PIN, SD_CS_PIN);

    if (!SD.begin(SD_CS_PIN, spiSD)) {
        Serial.println("[SD] ERR: SD.begin() failed");
        return false;
    }

    const char* dirs[] = { DIR_LC, DIR_SHT, DIR_BC,
                           DIR_AUDIO, DIR_TX, DIR_AUDIO_TX, DIR_SYSTEM };
    for (auto d : dirs) {
        if (!SD.exists(d)) SD.mkdir(d);
    }

    createIfMissing(LC_PATH,     "Timestamp,Weight_g");
    createIfMissing(SHT_PATH,    "Timestamp,Temperature_C,Humidity_pct");
    createIfMissing(LC_TX_PATH,  "Timestamp,Weight_g");
    createIfMissing(SHT_TX_PATH, "Timestamp,Temperature_C,Humidity_pct");
    createIfMissing(AF_PATH,     AF_HEADER);
    createIfMissing(AF_TX_PATH,  AF_HEADER);
    createIfMissing(EVENT_LOG_PATH, "Timestamp,Event,Detail");

    Serial.printf("[SD] Init OK  (%llu MB used / %llu MB)\n",
                  SD.usedBytes() / (1024ULL * 1024ULL),
                  SD.totalBytes() / (1024ULL * 1024ULL));
    return true;
}

// ── Night-sleep flag ──────────────────────────────────────────────────────────
// Reads /BootCount/night_flag.txt and returns its value (0 or 1).
// Returns 0 if the file is missing or unreadable (safe default = no morning email).
uint8_t readNightSleepFlag() {
    if (!SD.exists(NIGHT_FLAG_PATH)) {
        Serial.println("[SD] night_flag.txt missing – defaulting to 0");
        return 0;
    }

    File f = SD.open(NIGHT_FLAG_PATH, FILE_READ);
    if (!f) {
        Serial.println("[SD] ERR: cannot open night_flag.txt for read – defaulting to 0");
        return 0;
    }

    uint8_t val = 0;
    if (f.available()) {
        val = (uint8_t)(f.parseInt());   // reads the integer value stored in the file
    }
    f.close();

    Serial.printf("[SD] Read night_flag = %u\n", val);
    return val;
}

// Writes 0 or 1 to /BootCount/night_flag.txt.
void writeNightSleepFlag(uint8_t val) {
    SD.remove(NIGHT_FLAG_PATH);          // overwrite cleanly
    File f = SD.open(NIGHT_FLAG_PATH, FILE_WRITE);
    if (!f) {
        Serial.println("[SD] ERR: cannot open night_flag.txt for write");
        return;
    }
    f.println(val);
    f.flush();
    f.close();
    Serial.printf("[SD] Wrote night_flag = %u\n", val);
}

// ── Data writers ──────────────────────────────────────────────────────────────

void LoadCell_write(char* timestamp, float load) {
    File f1 = SD.open(LC_PATH, FILE_APPEND);
    if (f1) {
        f1.print(timestamp); f1.print(","); f1.println(load, 2);
        f1.flush(); f1.close();
    } else { Serial.println("[SD] ERR: LC permanent write failed"); }

    File f2 = SD.open(LC_TX_PATH, FILE_APPEND);
    if (f2) {
        f2.print(timestamp); f2.print(","); f2.println(load, 2);
        f2.flush(); f2.close();
        Serial.println("[SD] LC data saved.");
    } else { Serial.println("[SD] ERR: LC TX write failed"); }
}

void SHT_write(char* timestamp, float temp, float humi) {
    File f1 = SD.open(SHT_PATH, FILE_APPEND);
    if (f1) {
        f1.print(timestamp); f1.print(",");
        f1.print(temp, 2); f1.print(","); f1.println(humi, 2);
        f1.flush(); f1.close();
    } else { Serial.println("[SD] ERR: SHT permanent write failed"); }

    File f2 = SD.open(SHT_TX_PATH, FILE_APPEND);
    if (f2) {
        f2.print(timestamp); f2.print(",");
        f2.print(temp, 2); f2.print(","); f2.println(humi, 2);
        f2.flush(); f2.close();
        Serial.println("[SD] SHT data saved.");
    } else { Serial.println("[SD] ERR: SHT TX write failed"); }
}

void write_wav_header(File file, uint32_t data_size) {
    uint32_t file_size       = data_size + 36;
    uint16_t num_channels    = NUM_CHANNELS;
    uint32_t sample_rate     = SAMPLE_RATE;
    uint32_t byte_rate       = BYTE_RATE;
    uint16_t block_align     = NUM_CHANNELS * BYTES_PER_SAMPLE;
    uint16_t bits_per_sample = BITS_PER_SAMPLE;
    uint16_t audio_format    = 1;
    uint32_t fmt_size        = 16;

    file.write((uint8_t*)"RIFF",           4);
    file.write((uint8_t*)&file_size,       4);
    file.write((uint8_t*)"WAVE",           4);
    file.write((uint8_t*)"fmt ",           4);
    file.write((uint8_t*)&fmt_size,        4);
    file.write((uint8_t*)&audio_format,    2);
    file.write((uint8_t*)&num_channels,    2);
    file.write((uint8_t*)&sample_rate,     4);
    file.write((uint8_t*)&byte_rate,       4);
    file.write((uint8_t*)&block_align,     2);
    file.write((uint8_t*)&bits_per_sample, 2);
    file.write((uint8_t*)"data",           4);
    file.write((uint8_t*)&data_size,       4);
}

// Feature extractor is ~9 KB – keep it off the (small) setup() task stack.
static AudioFeatureExtractor s_extractor;

const char* record_wav_file(const DateTime& now, const char* /*saveDir*/, bool writeTx,
                            AudioFeatures* features) {
    static char perm_path[64];
    static char tx_path[64];

    if (features) { memset(features, 0, sizeof(*features)); features->valid = false; }

    buildUniqueFilename(now, DIR_AUDIO,    perm_path, sizeof(perm_path));
    buildUniqueFilename(now, DIR_AUDIO_TX, tx_path,   sizeof(tx_path));

    Serial.printf("[REC] Permanent : %s\n", perm_path);
    if (writeTx) Serial.printf("[REC] TX copy   : %s\n", tx_path);

    File perm = SD.open(perm_path, FILE_WRITE);
    File tx;
    if (writeTx) tx = SD.open(tx_path, FILE_WRITE);

    if (!perm) {
        Serial.println("[REC] ERR: cannot open permanent WAV");
        if (writeTx && tx) tx.close();
        return perm_path;
    }
    if (writeTx && !tx) {
        Serial.println("[REC] ERR: cannot open TX WAV");
        perm.close();
        return perm_path;
    }

    uint32_t total_samples = (uint32_t)SAMPLE_RATE * RECORD_TIME;
    uint32_t samples_done  = 0;
    int      failed_reads  = 0;

    // Provisional header; patched with the real size once recording ends.
    write_wav_header(perm, WAV_DATA_SIZE);
    if (writeTx) write_wav_header(tx, WAV_DATA_SIZE);

    s_extractor.begin((float)SAMPLE_RATE);

    static int32_t buf[I2S_BUFFER_SAMPLES];
    uint8_t out[I2S_BUFFER_SAMPLES * 3];

    Serial.println("[REC] Recording...");
    unsigned long t0 = millis();
    uint32_t next_progress = SAMPLE_RATE;

    while (samples_done < total_samples) {
        size_t to_read = (size_t)(total_samples - samples_done);
        if (to_read > I2S_BUFFER_SAMPLES) to_read = I2S_BUFFER_SAMPLES;

        int got = read_i2s_data(buf, to_read);
        if (got <= 0) {
            if (++failed_reads >= I2S_MAX_FAILED_READS) {
                Serial.println("[REC] ERR: microphone not responding - clip aborted");
                logEvent("AUDIO_ABORT", "microphone not responding");
                break;
            }
            continue;
        }
        failed_reads = 0;

        // Features are computed on the raw (un-gained) signal
        s_extractor.process(buf, (size_t)got);

        for (int i = 0; i < got; i++) {
            int32_t s = buf[i] * AUDIO_DIGITAL_GAIN;
            if (s >  8388607) s =  8388607;
            if (s < -8388608) s = -8388608;
            out[i * 3 + 0] =  s        & 0xFF;
            out[i * 3 + 1] = (s >>  8) & 0xFF;
            out[i * 3 + 2] = (s >> 16) & 0xFF;
        }
        perm.write(out, (size_t)got * 3);
        if (writeTx) tx.write(out, (size_t)got * 3);

        samples_done += (uint32_t)got;
        wdt_feed();

        if (samples_done >= next_progress) {
            Serial.printf("  %lu/%d s (%d%%)\n",
                          (unsigned long)(samples_done / SAMPLE_RATE), RECORD_TIME,
                          (int)((samples_done * 100ull) / total_samples));
            next_progress += SAMPLE_RATE;
        }
    }

    // Patch header with the number of bytes actually written
    const uint32_t data_bytes = samples_done * BYTES_PER_SAMPLE;
    if (data_bytes != (uint32_t)WAV_DATA_SIZE) {
        perm.seek(0); write_wav_header(perm, data_bytes);
        if (writeTx) { tx.seek(0); write_wav_header(tx, data_bytes); }
    }

    perm.flush(); perm.close();
    if (writeTx) { tx.flush(); tx.close(); }

    Serial.printf("[REC] Done in %.2f s  |  %lu samples  |  %s\n",
                  (millis() - t0) / 1000.0f, (unsigned long)samples_done, perm_path);

    if (features) {
        s_extractor.finish(*features);
        if (features->valid) {
            Serial.printf("[REC] Features: %.1f dBFS  peak %.0f Hz  centroid %.0f Hz\n",
                          features->rms_dbfs, features->peak_hz, features->centroid_hz);
        }
    }
    return perm_path;
}

// ── Audio feature log ─────────────────────────────────────────────────────────
void AudioFeatures_write(const char* timestamp, const char* wavPath, const AudioFeatures& f) {
    const char* slash = strrchr(wavPath, '/');
    char line[200];
    int n = snprintf(line, sizeof(line), "%s,%s,%.2f,%.1f,%.1f",
                     timestamp, slash ? slash + 1 : wavPath,
                     f.rms_dbfs, f.peak_hz, f.centroid_hz);
    for (int b = 0; b < AF_NUM_BANDS && n > 0 && n < (int)sizeof(line); b++) {
        n += snprintf(line + n, sizeof(line) - n, ",%.4f", f.band_frac[b]);
    }

    const char* paths[] = { AF_PATH, AF_TX_PATH };
    for (auto p : paths) {
        File fh = SD.open(p, FILE_APPEND);
        if (!fh) { Serial.printf("[SD] ERR: features write failed: %s\n", p); continue; }
        fh.println(line);
        fh.flush(); fh.close();
    }
}

// ── Event log (faults, resets, OTA) ───────────────────────────────────────────
void logEvent(const char* type, const char* detail) {
    char ts[25];
    Time_(ts);
    File f = SD.open(EVENT_LOG_PATH, FILE_APPEND);
    if (!f) return;
    f.printf("%s,%s,%s\n", ts, type, detail ? detail : "");
    f.flush(); f.close();
    Serial.printf("[EVENT] %s %s\n", type, detail ? detail : "");
}

// ── Cloud outbox (NDJSON, one record per line) ────────────────────────────────
void cloudOutbox_append(const char* jsonLine) {
    File f = SD.open(CLOUD_TX_PATH, FILE_APPEND);
    if (!f) { Serial.println("[SD] ERR: cloud outbox write failed"); return; }
    f.println(jsonLine);
    f.flush(); f.close();
}

void cloudOutbox_clear() {
    SD.remove(CLOUD_TX_PATH);
    Serial.println("[SD] Cloud outbox cleared.");
}

void clearTxFiles() {
    SD.remove(LC_TX_PATH);
    File f1 = SD.open(LC_TX_PATH, FILE_WRITE);
    if (f1) { f1.println("Timestamp,Weight_g"); f1.flush(); f1.close();
              Serial.println("[SD] LC TX CSV cleared."); }

    SD.remove(SHT_TX_PATH);
    File f2 = SD.open(SHT_TX_PATH, FILE_WRITE);
    if (f2) { f2.println("Timestamp,Temperature_C,Humidity_pct"); f2.flush(); f2.close();
              Serial.println("[SD] SHT TX CSV cleared."); }

    SD.remove(AF_TX_PATH);
    File f3 = SD.open(AF_TX_PATH, FILE_WRITE);
    if (f3) { f3.println(AF_HEADER); f3.flush(); f3.close();
              Serial.println("[SD] Features TX CSV cleared."); }

    File dir = SD.open(DIR_AUDIO_TX);
    if (dir) {
        File entry = dir.openNextFile();
        while (entry) {
            if (!entry.isDirectory()) {
                char full[80];
                snprintf(full, sizeof(full), "%s/%s", DIR_AUDIO_TX, entry.name());
                entry.close();
                SD.remove(full);
                Serial.print("[SD] Deleted TX WAV: "); Serial.println(full);
            } else { entry.close(); }
            entry = dir.openNextFile();
        }
        dir.close();
    }
}

void SD_Sleep() {
    SD.end();
    spiSD.end();
    Serial.println("[SD] Card unmounted and SPI released.");
}