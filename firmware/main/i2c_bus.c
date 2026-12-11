#include "i2c_bus.h"
#include "sdkconfig.h"
#include "driver/i2c_master.h"
#include "esp_log.h"

#define I2C_FREQ_HZ     100000
#define I2C_TIMEOUT_MS  100
#define MAX_DEVICES     4

static const char *TAG = "i2c";
static i2c_master_bus_handle_t s_bus;

static struct { uint8_t addr; i2c_master_dev_handle_t dev; } s_devs[MAX_DEVICES];

esp_err_t i2c_bus_init(void)
{
    if (s_bus) return ESP_OK;
    const i2c_master_bus_config_t cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = CONFIG_HS_PIN_I2C_SDA,
        .scl_io_num = CONFIG_HS_PIN_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    esp_err_t err = i2c_new_master_bus(&cfg, &s_bus);
    if (err != ESP_OK) ESP_LOGE(TAG, "bus init failed: %s", esp_err_to_name(err));
    return err;
}

void i2c_bus_deinit(void)
{
    for (int i = 0; i < MAX_DEVICES; i++) {
        if (s_devs[i].dev) i2c_master_bus_rm_device(s_devs[i].dev);
        s_devs[i].dev = NULL;
        s_devs[i].addr = 0;
    }
    if (s_bus) i2c_del_master_bus(s_bus);
    s_bus = NULL;
}

static i2c_master_dev_handle_t dev_for(uint8_t addr)
{
    for (int i = 0; i < MAX_DEVICES; i++) {
        if (s_devs[i].dev && s_devs[i].addr == addr) return s_devs[i].dev;
    }
    for (int i = 0; i < MAX_DEVICES; i++) {
        if (!s_devs[i].dev) {
            const i2c_device_config_t dc = {
                .dev_addr_length = I2C_ADDR_BIT_LEN_7,
                .device_address = addr,
                .scl_speed_hz = I2C_FREQ_HZ,
            };
            if (i2c_master_bus_add_device(s_bus, &dc, &s_devs[i].dev) != ESP_OK) return NULL;
            s_devs[i].addr = addr;
            return s_devs[i].dev;
        }
    }
    return NULL;
}

bool i2c_bus_probe(uint8_t addr)
{
    return s_bus && i2c_master_probe(s_bus, addr, I2C_TIMEOUT_MS) == ESP_OK;
}

esp_err_t i2c_bus_write(uint8_t addr, const uint8_t *data, size_t len)
{
    i2c_master_dev_handle_t d = s_bus ? dev_for(addr) : NULL;
    return d ? i2c_master_transmit(d, data, len, I2C_TIMEOUT_MS) : ESP_ERR_INVALID_STATE;
}

esp_err_t i2c_bus_read(uint8_t addr, uint8_t *data, size_t len)
{
    i2c_master_dev_handle_t d = s_bus ? dev_for(addr) : NULL;
    return d ? i2c_master_receive(d, data, len, I2C_TIMEOUT_MS) : ESP_ERR_INVALID_STATE;
}

esp_err_t i2c_bus_write_read(uint8_t addr, const uint8_t *wr, size_t wlen,
                             uint8_t *rd, size_t rlen)
{
    i2c_master_dev_handle_t d = s_bus ? dev_for(addr) : NULL;
    return d ? i2c_master_transmit_receive(d, wr, wlen, rd, rlen, I2C_TIMEOUT_MS)
             : ESP_ERR_INVALID_STATE;
}
