#ifndef SD_CARD_H
#define SD_CARD_H

#include "config.h"
#include "audio_features.h"
#include <RTClib.h>

extern const char* DIR_LC;
extern const char* DIR_SHT;
extern const char* DIR_BC;
extern const char* DIR_AUDIO;
extern const char* DIR_TX;
extern const char* DIR_AUDIO_TX;
extern const char* DIR_SYSTEM;

extern const char* LC_PATH;
extern const char* SHT_PATH;
extern const char* AF_PATH;

extern const char* LC_TX_PATH;
extern const char* SHT_TX_PATH;
extern const char* AF_TX_PATH;
extern const char* CLOUD_TX_PATH;
extern const char* EVENT_LOG_PATH;

bool        Init_SD();
void        LoadCell_write(char* timestamp, float load);
void        SHT_write(char* timestamp, float temp, float humi);

// Records RECORD_TIME seconds of audio to /Audio (and /Transmit/Audio when
// writeTx). If features is non-null, acoustic features are computed on the fly.
const char* record_wav_file(const DateTime& now, const char* saveDir, bool writeTx = false,
                            AudioFeatures* features = nullptr);
void        write_wav_header(File file, uint32_t data_size);
void        AudioFeatures_write(const char* timestamp, const char* wavPath, const AudioFeatures& f);

void        clearTxFiles();
void        SD_Sleep();

// Night-sleep flag persisted in /BootCount/night_flag.txt (0 = normal, 1 = night)
uint8_t     readNightSleepFlag();
void        writeNightSleepFlag(uint8_t val);

// Appends "timestamp,type,detail" to /System/events.log (faults, resets, OTA…)
void        logEvent(const char* type, const char* detail);

// Cloud outbox: newline-delimited JSON records waiting for upload
void        cloudOutbox_append(const char* jsonLine);
void        cloudOutbox_clear();

#endif // SD_CARD_H
