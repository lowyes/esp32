#include "i2c_bus.h"

#include "esp_log.h"

static const char *TAG = "i2c";
static i2c_master_bus_handle_t s_bus = NULL;

void i2c_bus_init(gpio_num_t sda, gpio_num_t scl)
{
    if (s_bus != NULL) {
        ESP_LOGW(TAG, "I2C 总线已初始化, 忽略重复调用");
        return;
    }

    i2c_master_bus_config_t cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = sda,
        .scl_io_num = scl,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        /* 模块板一般自带 4.7k 上拉; 用裸芯片时打开内部上拉 */
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&cfg, &s_bus));
    ESP_LOGI(TAG, "总线就绪 (SDA=GPIO%d, SCL=GPIO%d)", sda, scl);
}

void i2c_bus_scan(void)
{
    if (s_bus == NULL) {
        ESP_LOGW(TAG, "总线未初始化, 无法扫描");
        return;
    }
    ESP_LOGI(TAG, "扫描 I2C 总线...");
    int found = 0;
    for (uint8_t addr = 0x08; addr < 0x78; addr++) {
        if (i2c_master_probe(s_bus, addr, 50) == ESP_OK) {
            ESP_LOGI(TAG, "  发现设备: 0x%02X", addr);
            found++;
        }
    }
    if (found == 0) {
        ESP_LOGW(TAG, "  没有设备应答, 检查供电/接线/上拉");
    }
}

i2c_master_bus_handle_t i2c_bus_get(void)
{
    return s_bus;
}
