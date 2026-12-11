/*
 * 片内温度采样任务
 */
#include "temp_sensor.h"

#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/temperature_sensor.h"
#include "esp_log.h"

static const char *TAG = "temp";

static uint32_t s_period_ms = 1000;
static temperature_sensor_handle_t s_sensor = NULL;

static void temp_task(void *arg)
{
    (void)arg;
    float celsius = 0;

    while (true) {
        esp_err_t err = temperature_sensor_get_celsius(s_sensor, &celsius);
        if (err == ESP_OK) {
            /* 也输出 Teleplot 格式, 方便可视化曲线: >temp:27.4 */
            ESP_LOGI(TAG, "芯片温度: %.1f °C", celsius);
            printf(">temp:%.1f\n", celsius);
        } else {
            /* 循环里不用 ESP_ERROR_CHECK: 一次瞬时失败不该重启整机 */
            ESP_LOGW(TAG, "读取温度失败: %s", esp_err_to_name(err));
        }
        vTaskDelay(pdMS_TO_TICKS(s_period_ms));
    }
}

void temp_sensor_start(uint32_t period_ms)
{
    s_period_ms = period_ms;

    /* 量程 -10~80°C: 范围越窄精度越高, 超出范围会返回错误而不是瞎猜 */
    temperature_sensor_config_t cfg = TEMPERATURE_SENSOR_CONFIG_DEFAULT(-10, 80);
    ESP_ERROR_CHECK(temperature_sensor_install(&cfg, &s_sensor));
    ESP_ERROR_CHECK(temperature_sensor_enable(s_sensor));

    xTaskCreate(temp_task, "temp", 4096, NULL, 3, NULL);
    ESP_LOGI(TAG, "温度传感器就绪 (%lu ms 一次)", (unsigned long)period_ms);
}
