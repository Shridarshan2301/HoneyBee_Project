/*
 * hs_config.h – fixed constants and helpers around the menuconfig options.
 * Every tunable lives in Kconfig.projbuild (idf.py menuconfig → HiveSense).
 */
#pragma once

#include <stdlib.h>
#include "sdkconfig.h"

/* Audio format */
#define HS_SAMPLE_RATE       16000
#define HS_BITS_PER_SAMPLE   24
#define HS_I2S_CHUNK         512        /* samples per read (= FFT size)     */
#define HS_I2S_TIMEOUT_MS    1000
#define HS_I2S_MAX_FAILS     5

/* Network timeouts */
#define HS_WIFI_TIMEOUT_MS   25000
#define HS_HTTP_TIMEOUT_MS   30000

/* SD-card layout */
#define HS_MOUNT             "/sdcard"
#define HS_DIR_LC            HS_MOUNT "/LoadCell"
#define HS_DIR_SHT           HS_MOUNT "/SHT45"
#define HS_DIR_BATT          HS_MOUNT "/Battery"
#define HS_DIR_AUDIO         HS_MOUNT "/Audio"
#define HS_DIR_SYSTEM        HS_MOUNT "/System"
#define HS_DIR_TX            HS_MOUNT "/Transmit"
#define HS_DIR_TX_AUDIO      HS_MOUNT "/Transmit/Audio"

#define HS_FILE_LC           HS_DIR_LC     "/data.csv"
#define HS_FILE_LC_OFFSET    HS_DIR_LC     "/offset.txt"
#define HS_FILE_SHT          HS_DIR_SHT    "/data.csv"
#define HS_FILE_BATT         HS_DIR_BATT   "/data.csv"
#define HS_FILE_FEATURES     HS_DIR_AUDIO  "/features.csv"
#define HS_FILE_EVENTS       HS_DIR_SYSTEM "/events.log"
#define HS_FILE_BOOTCOUNT    HS_DIR_SYSTEM "/bootcount.txt"
#define HS_FILE_NIGHTFLAG    HS_DIR_SYSTEM "/night_flag.txt"

#define HS_TX_LC             HS_DIR_TX "/lc_tx.csv"
#define HS_TX_SHT            HS_DIR_TX "/sht_tx.csv"
#define HS_TX_BATT           HS_DIR_TX "/batt_tx.csv"
#define HS_TX_FEATURES       HS_DIR_TX "/features_tx.csv"
#define HS_TX_EVENTS         HS_DIR_TX "/events_tx.log"

/* CSV headers */
#define HS_HDR_LC            "timestamp,weight_g,raw_counts"
#define HS_HDR_SHT           "timestamp,temperature_c,humidity_pct"
#define HS_HDR_BATT          "timestamp,voltage_v,soc_pct"
#define HS_HDR_FEATURES      "timestamp,file,rms_dbfs,peak_hz,centroid_hz," \
                             "b100_200,b200_300,b300_400,b400_500,b500_600,b600_1000"

/* Kconfig string → number helpers (Kconfig has no float type) */
static inline double hs_latitude(void)  { return strtod(CONFIG_HS_LATITUDE, NULL); }
static inline double hs_longitude(void) { return strtod(CONFIG_HS_LONGITUDE, NULL); }
static inline float  hs_lc_scale(void)  { return strtof(CONFIG_HS_LC_SCALE, NULL); }
