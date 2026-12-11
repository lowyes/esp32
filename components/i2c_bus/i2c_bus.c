#include "i2c_bus.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_log.h"

static const char *TAG = "i2c";
static i2c_master_bus_handle_t s_bus = NULL;

void i2c_bus_init(gpio_num_t sda, gpio_num_t scl)
{
    if (s_bus != NULL) {
        ESP_LOGW(TAG, "I2C 总线已初始化, 忽略重复调用");
        return;
    }

    /* 诊断: 先把两根线配成上拉输入, 读空闲电平。
     * 正常应都是 1(被上拉拉高); 读到 0 说明线被拉死(短路/接错脚)。 */
    gpio_config_t diag = {
        .pin_bit_mask = (1ULL << sda) | (1ULL << scl),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&diag);
    vTaskDelay(pdMS_TO_TICKS(2));
    ESP_LOGI(TAG, "线路电平: SDA=%d SCL=%d (空闲应为 1)",
             gpio_get_level(sda), gpio_get_level(scl));

    /* 诊断二: 关掉内部上拉再读一次。
     * 模块板一般自带 4.7k 上拉, 若仍为 1 说明线确实接到了模块;
     * 若变成 0/跳变, 说明模块的 SDA/SCL 没接上(或模块无上拉)。 */
    diag.pull_up_en = GPIO_PULLUP_DISABLE;
    gpio_config(&diag);
    vTaskDelay(pdMS_TO_TICKS(2));
    ESP_LOGI(TAG, "关内部上拉后: SDA=%d SCL=%d (1=模块自带拉高, 0=未连接)",
             gpio_get_level(sda), gpio_get_level(scl));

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

    /* 诊断: BMI270 只可能在这两个地址, 单独探一次并打印错误码 */
    const uint8_t bmi_addrs[] = { 0x68, 0x69 };
    for (int i = 0; i < 2; i++) {
        esp_err_t e = i2c_master_probe(s_bus, bmi_addrs[i], 100);
        ESP_LOGI(TAG, "  probe 0x%02X -> %s", bmi_addrs[i], esp_err_to_name(e));
    }
}

i2c_master_bus_handle_t i2c_bus_get(void)
{
    return s_bus;
}
