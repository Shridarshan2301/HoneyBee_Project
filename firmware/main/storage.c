#include "storage.h"
#include "hs_config.h"
#include "wdt.h"

#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "driver/sdspi_host.h"
#include "driver/spi_common.h"
#include "esp_log.h"

static const char *TAG = "storage";

static sdmmc_card_t *s_card;
static bool s_bus_ready;

static const char *const DIRS[] = {
    HS_DIR_LC, HS_DIR_SHT, HS_DIR_BATT, HS_DIR_AUDIO,
    HS_DIR_SYSTEM, HS_DIR_TX, HS_DIR_TX_AUDIO,
};

esp_err_t storage_mount(void)
{
    if (s_card) return ESP_OK;

    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = SPI2_HOST;
    host.max_freq_khz = 10000;

    if (!s_bus_ready) {
        const spi_bus_config_t bus = {
            .mosi_io_num = CONFIG_HS_PIN_SD_MOSI,
            .miso_io_num = CONFIG_HS_PIN_SD_MISO,
            .sclk_io_num = CONFIG_HS_PIN_SD_SCK,
            .quadwp_io_num = -1,
            .quadhd_io_num = -1,
            .max_transfer_sz = 4096,
        };
        esp_err_t err = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO);
        if (err != ESP_OK) { ESP_LOGE(TAG, "SPI bus: %s", esp_err_to_name(err)); return err; }
        s_bus_ready = true;
    }

    sdspi_device_config_t slot = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot.gpio_cs = (gpio_num_t)CONFIG_HS_PIN_SD_CS;
    slot.host_id = SPI2_HOST;

    const esp_vfs_fat_mount_config_t mount = {
        .format_if_mount_failed = false,
        .max_files = 4,
        .allocation_unit_size = 16 * 1024,
    };
    esp_err_t err = esp_vfs_fat_sdspi_mount(HS_MOUNT, &host, &slot, &mount, &s_card);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "SD mount failed: %s", esp_err_to_name(err));
        s_card = NULL;
        return err;
    }
    for (size_t i = 0; i < sizeof(DIRS) / sizeof(DIRS[0]); i++) mkdir(DIRS[i], 0775);
    ESP_LOGI(TAG, "SD mounted (%llu MB)",
             (unsigned long long)s_card->csd.capacity * s_card->csd.sector_size / (1024 * 1024));
    return ESP_OK;
}

void storage_unmount(void)
{
    if (s_card) esp_vfs_fat_sdcard_unmount(HS_MOUNT, s_card);
    s_card = NULL;
    if (s_bus_ready) spi_bus_free(SPI2_HOST);
    s_bus_ready = false;
}

bool storage_mounted(void) { return s_card != NULL; }

void storage_timestamp(char *buf, size_t len)
{
    time_t now = time(NULL);
    struct tm t;
    localtime_r(&now, &t);
    strftime(buf, len, "%Y-%m-%d %H:%M:%S", &t);
}

bool storage_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

long storage_file_size(const char *path)
{
    struct stat st;
    return (stat(path, &st) == 0) ? (long)st.st_size : -1;
}

esp_err_t storage_append_row(const char *path, const char *header, const char *row)
{
    if (!s_card) return ESP_ERR_INVALID_STATE;
    const bool fresh = !storage_exists(path);
    FILE *f = fopen(path, "a");
    if (!f) { ESP_LOGE(TAG, "cannot append %s", path); return ESP_FAIL; }
    if (fresh && header) fprintf(f, "%s\n", header);
    fprintf(f, "%s\n", row);
    fclose(f);
    return ESP_OK;
}

esp_err_t storage_record(const char *archive, const char *tx, const char *header, const char *row)
{
    esp_err_t err = storage_append_row(archive, header, row);
    if (tx) {
        esp_err_t e2 = storage_append_row(tx, header, row);
        if (err == ESP_OK) err = e2;
    }
    return err;
}

void storage_log_event(const char *fmt, ...)
{
    char msg[160], ts[24], line[200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    ESP_LOGI(TAG, "event: %s", msg);
    if (!s_card) return;
    storage_timestamp(ts, sizeof(ts));
    snprintf(line, sizeof(line), "%s,%s", ts, msg);
    storage_record(HS_FILE_EVENTS, HS_TX_EVENTS, "timestamp,event", line);
}

bool storage_read_int(const char *path, int32_t *out)
{
    if (!s_card) return false;
    FILE *f = fopen(path, "r");
    if (!f) return false;
    long v;
    const bool ok = fscanf(f, "%ld", &v) == 1;
    fclose(f);
    if (ok) *out = (int32_t)v;
    return ok;
}

esp_err_t storage_write_int(const char *path, int32_t value)
{
    if (!s_card) return ESP_ERR_INVALID_STATE;
    FILE *f = fopen(path, "w");
    if (!f) return ESP_FAIL;
    fprintf(f, "%ld\n", (long)value);
    fclose(f);
    return ESP_OK;
}

esp_err_t storage_copy(const char *src, const char *dst)
{
    FILE *in = fopen(src, "rb");
    if (!in) return ESP_FAIL;
    FILE *out = fopen(dst, "wb");
    if (!out) { fclose(in); return ESP_FAIL; }

    static uint8_t buf[4096];
    size_t n;
    esp_err_t err = ESP_OK;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) { err = ESP_FAIL; break; }
        wdt_feed();
    }
    fclose(in);
    fclose(out);
    if (err != ESP_OK) remove(dst);
    return err;
}
