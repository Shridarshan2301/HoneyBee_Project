#include "mic.h"
#include "wdt.h"
#include "hs_config.h"

#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "driver/i2s_std.h"
#include "esp_log.h"

static const char *TAG = "mic";

#define FLUSH_SAMPLES 4096                      /* discard mic start-up silence */

static int32_t    s_dma[HS_I2S_CHUNK];
static uint8_t    s_pcm[HS_I2S_CHUNK * 3];
static af_state_t s_af;                         /* ~9 KB, kept off the stack */

static void write_le16(uint8_t *p, uint16_t v) { p[0] = v & 0xFF; p[1] = v >> 8; }
static void write_le32(uint8_t *p, uint32_t v)
{
    p[0] = v & 0xFF; p[1] = (v >> 8) & 0xFF; p[2] = (v >> 16) & 0xFF; p[3] = v >> 24;
}

static void wav_header(uint8_t h[44], uint32_t data_bytes)
{
    const uint16_t channels = 1, bits = HS_BITS_PER_SAMPLE;
    const uint32_t byte_rate = HS_SAMPLE_RATE * channels * bits / 8;
    memcpy(h, "RIFF", 4);       write_le32(h + 4, 36 + data_bytes);
    memcpy(h + 8, "WAVEfmt ", 8);
    write_le32(h + 16, 16);     write_le16(h + 20, 1);          /* PCM */
    write_le16(h + 22, channels);
    write_le32(h + 24, HS_SAMPLE_RATE);
    write_le32(h + 28, byte_rate);
    write_le16(h + 32, channels * bits / 8);
    write_le16(h + 34, bits);
    memcpy(h + 36, "data", 4);  write_le32(h + 40, data_bytes);
}

static i2s_chan_handle_t mic_open(void)
{
    i2s_chan_handle_t rx = NULL;
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num  = 8;
    chan_cfg.dma_frame_num = 256;
    if (i2s_new_channel(&chan_cfg, NULL, &rx) != ESP_OK) return NULL;

    i2s_std_config_t std_cfg = {
        .clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(HS_SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = (gpio_num_t)CONFIG_HS_PIN_I2S_BCLK,
            .ws   = (gpio_num_t)CONFIG_HS_PIN_I2S_WS,
            .dout = I2S_GPIO_UNUSED,
            .din  = (gpio_num_t)CONFIG_HS_PIN_I2S_DIN,
        },
    };
    std_cfg.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;

    if (i2s_channel_init_std_mode(rx, &std_cfg) != ESP_OK || i2s_channel_enable(rx) != ESP_OK) {
        i2s_del_channel(rx);
        return NULL;
    }
    return rx;
}

static void mic_close(i2s_chan_handle_t rx)
{
    i2s_channel_disable(rx);
    i2s_del_channel(rx);
}

/* Reads up to HS_I2S_CHUNK samples (24-bit signed in int32). Bounded time. */
static size_t mic_read(i2s_chan_handle_t rx, int32_t *out)
{
    size_t got_bytes = 0;
    esp_err_t err = i2s_channel_read(rx, s_dma, sizeof(s_dma), &got_bytes,
                                     pdMS_TO_TICKS(HS_I2S_TIMEOUT_MS));
    if (err != ESP_OK) return 0;
    const size_t n = got_bytes / sizeof(int32_t);
    for (size_t i = 0; i < n; i++) out[i] = s_dma[i] >> 8;
    return n;
}

esp_err_t mic_record_wav(const char *path, audio_features_t *features)
{
    i2s_chan_handle_t rx = mic_open();
    if (!rx) { ESP_LOGE(TAG, "I2S init failed"); return ESP_FAIL; }

    static int32_t buf[HS_I2S_CHUNK];
    for (int flushed = 0, tries = 0; flushed < FLUSH_SAMPLES && tries < 20; tries++) {
        flushed += (int)mic_read(rx, buf);
    }

    FILE *f = fopen(path, "wb");
    if (!f) { mic_close(rx); ESP_LOGE(TAG, "cannot open %s", path); return ESP_FAIL; }

    uint8_t hdr[44];
    wav_header(hdr, 0);
    fwrite(hdr, 1, sizeof(hdr), f);

    if (features) af_begin(&s_af, HS_SAMPLE_RATE);

    const uint32_t target = (uint32_t)HS_SAMPLE_RATE * CONFIG_HS_AUDIO_SECONDS;
    uint32_t total = 0;
    int fails = 0;
    bool any_signal = false;

    while (total < target && fails < HS_I2S_MAX_FAILS) {
        size_t n = mic_read(rx, buf);
        if (n == 0) { fails++; continue; }
        if (n > target - total) n = target - total;

        if (features) af_process(&s_af, buf, n);    /* features use raw samples */

        for (size_t i = 0; i < n; i++) {
            if (buf[i] != 0 && buf[i] != -1) any_signal = true;
            int64_t s = (int64_t)buf[i] * CONFIG_HS_AUDIO_GAIN;
            if (s >  8388607) s =  8388607;
            if (s < -8388608) s = -8388608;
            const uint32_t u = (uint32_t)(int32_t)s;
            s_pcm[i * 3 + 0] = u & 0xFF;
            s_pcm[i * 3 + 1] = (u >> 8) & 0xFF;
            s_pcm[i * 3 + 2] = (u >> 16) & 0xFF;
        }
        fwrite(s_pcm, 3, n, f);
        total += n;
        wdt_feed();
    }

    /* Patch the header with the real data size (also for an aborted clip). */
    wav_header(hdr, total * 3);
    fseek(f, 0, SEEK_SET);
    fwrite(hdr, 1, sizeof(hdr), f);
    fclose(f);
    mic_close(rx);

    if (features) af_finish(&s_af, features);

    if (total == 0 || !any_signal) {
        ESP_LOGW(TAG, "no audio data: microphone missing?");
        remove(path);
        return ESP_ERR_NOT_FOUND;
    }
    if (total < target) {
        ESP_LOGW(TAG, "clip truncated: %lu / %lu samples", (unsigned long)total, (unsigned long)target);
    }
    ESP_LOGI(TAG, "%s: %lu samples", path, (unsigned long)total);
    return ESP_OK;
}
