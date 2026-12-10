#include "audio.h"
#include "config.h"

i2s_chan_handle_t rx_chan = NULL;

static int32_t s_dma_buf[I2S_BUFFER_SAMPLES];

#define FLUSH_SAMPLES  (2048)

void init_i2s_mic() {
    Serial.println("[I2S] Initialising ICS43434 (24-bit mono)...");

    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO,I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num  = 8;    // 8 descriptors in the ring
    chan_cfg.dma_frame_num = 256;  // 256 frames each (was 512)
    // Total ring = 8 × 256 = 2048 frames = 128 ms at 16 kHz

    esp_err_t err = i2s_new_channel(&chan_cfg, NULL, &rx_chan);
    if (err != ESP_OK) {
        Serial.printf("[I2S] ERR: i2s_new_channel: %s\n", esp_err_to_name(err));
        return;
    }

    i2s_std_config_t std_cfg = {
        .clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
                        I2S_DATA_BIT_WIDTH_32BIT,
                        I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = (gpio_num_t)I2S_BCLK,
            .ws   = (gpio_num_t)I2S_WS,
            .dout = I2S_GPIO_UNUSED,
            .din  = (gpio_num_t)I2S_DIN,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv   = false,
            },
        },
    };
    std_cfg.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;

    err = i2s_channel_init_std_mode(rx_chan, &std_cfg);
    if (err != ESP_OK) {
        Serial.printf("[I2S] ERR: init_std_mode: %s\n", esp_err_to_name(err));
        return;
    }

    err = i2s_channel_enable(rx_chan);
    if (err != ESP_OK) {
        Serial.printf("[I2S] ERR: channel_enable: %s\n", esp_err_to_name(err));
        return;
    }

    // ── FIX BUG 1: flush startup zeros ───────────────────────────────────────
    // Read and discard FLUSH_SAMPLES worth of data.  This drains the DMA ring
    // of the mic's ~512-cycle startup silence so that every subsequent call to
    // read_i2s_data() receives genuine audio from the first byte.
    Serial.println("[I2S] Flushing startup buffer...");
    int32_t flush_buf[I2S_BUFFER_SAMPLES];
    int remaining = FLUSH_SAMPLES;
    while (remaining > 0) {
        int chunk = (remaining > I2S_BUFFER_SAMPLES) ? I2S_BUFFER_SAMPLES : remaining;
        size_t bytes_to_read = (size_t)chunk * sizeof(int32_t);
        size_t bytes_read    = 0;
        i2s_channel_read(rx_chan, flush_buf, bytes_to_read, &bytes_read, pdMS_TO_TICKS(200));
        int got = (int)(bytes_read / sizeof(int32_t));
        remaining -= (got > 0) ? got : chunk;  // advance even on short read
    }

    Serial.println("[I2S] Microphone ready (16 kHz, 24-bit, mono).");
}

// ── read_i2s_data ─────────────────────────────────────────────────────────────
// Fills buffer with exactly num_samples 24-bit signed values (in int32_t).
// ICS43434: audio is in bits [31:8] of the 32-bit I2S word → right-shift by 8.
// Keeps reading until the full count is collected. Each read is bounded by
// I2S_READ_TIMEOUT_MS so a dead/disconnected mic can never hang the device;
// on timeout the samples collected so far are returned (possibly 0).
int read_i2s_data(int32_t* buffer, size_t num_samples) {
    if (!rx_chan || !buffer || num_samples == 0) return 0;
    if (num_samples > I2S_BUFFER_SAMPLES) num_samples = I2S_BUFFER_SAMPLES;

    size_t collected = 0;
    int    empty_reads = 0;

    while (collected < num_samples) {
        size_t want       = num_samples - collected;
        size_t bytes_want = want * sizeof(int32_t);
        size_t bytes_got  = 0;

        esp_err_t err = i2s_channel_read(rx_chan,
                                         s_dma_buf,
                                         bytes_want,
                                         &bytes_got,
                                         pdMS_TO_TICKS(I2S_READ_TIMEOUT_MS));
        if (err == ESP_ERR_TIMEOUT) {
            Serial.println("[I2S] WARN: read timeout");
            break;
        }
        if (err != ESP_OK) {
            Serial.printf("[I2S] ERR: channel_read: %s\n", esp_err_to_name(err));
            break;
        }

        size_t got = bytes_got / sizeof(int32_t);
        if (got == 0) {                         // spurious empty read – bounded retry
            if (++empty_reads >= 3) break;
            continue;
        }

        // Right-shift each 32-bit DMA word by 8 → signed 24-bit in int32_t
        for (size_t i = 0; i < got; i++) {
            buffer[collected + i] = s_dma_buf[i] >> 8;
        }
        collected += got;
    }

    return (int)collected;
}

// ── deinit_i2s_mic ────────────────────────────────────────────────────────────
void deinit_i2s_mic() {
    if (rx_chan) {
        i2s_channel_disable(rx_chan);
        i2s_del_channel(rx_chan);
        rx_chan = NULL;
        Serial.println("[I2S] Microphone de-initialised.");
    }
}