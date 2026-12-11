/*
 * BMI270 采样任务
 *
 * 注意: BMI270 不是"上电就能读"的芯片, 必须先把 8KB 配置固件写进芯片,
 * 否则 CHIP_ID 能读到但数据全是 0。bmi270_driver 已经替我们处理了配置上传,
 * 所以只需 create -> start -> 读数据。
 */
#include "imu.h"

#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

#include "bmi270.h"
#include "i2c_bus.h"

#define SAMPLE_MS 20   /* 50Hz 采样 */

static const char *TAG = "imu";

static void imu_task(void *arg)
{
    (void)arg;
    bmi270_handle_t *handle = NULL;

    /* 1. 绑定 I2C 设备 */
    const bmi270_driver_config_t drv = {
        .addr      = (uint8_t)CONFIG_IMU_I2C_ADDR,
        .interface = BMI270_USE_I2C,
        .i2c_bus   = i2c_bus_get(),
    };
    esp_err_t err = bmi270_create(&drv, &handle);
    if (err != ESP_OK) {
        /* 不 abort: 传感器没接时其它功能照常工作 */
        ESP_LOGE(TAG, "初始化失败: %s", esp_err_to_name(err));
        ESP_LOGE(TAG, "检查: 供电 3.3V / SDA SCL 接线 / 地址 0x68 或 0x69");
        i2c_bus_scan();   /* 打印总线上实际应答的地址 */
        vTaskDelete(NULL);
        return;
    }

    uint8_t chip_id = 0;
    if (bmi270_get_chip_id(handle, &chip_id) == ESP_OK) {
        ESP_LOGI(TAG, "CHIP_ID = 0x%02X (BMI270 应为 0x24)", chip_id);
    }

    /* 2. 配置量程和采样率: 加速度 ±4g, 陀螺仪 ±500°/s */
    const bmi270_config_t cfg = {
        .acce_odr   = BMI270_ACC_ODR_100_HZ,
        .acce_range = BMI270_ACC_RANGE_4_G,
        .gyro_odr   = BMI270_GYR_ODR_100_HZ,
        .gyro_range = BMI270_GYR_RANGE_500_DPS,
    };
    err = bmi270_start(handle, &cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "启动测量失败: %s", esp_err_to_name(err));
        vTaskDelete(NULL);
        return;
    }
    ESP_LOGI(TAG, "开始采样 (50Hz, ±4g / ±500dps)");

    /* 3. 循环读取, 组件返回的已经是物理单位: g 和 dps(度/秒) */
    while (true) {
        float ax, ay, az, gx, gy, gz;

        if (bmi270_get_acce_data(handle, &ax, &ay, &az) == ESP_OK &&
            bmi270_get_gyro_data(handle, &gx, &gy, &gz) == ESP_OK) {

            ESP_LOGI(TAG, "acc %.2f %.2f %.2f g | gyro %.1f %.1f %.1f dps",
                     ax, ay, az, gx, gy, gz);

            /* Teleplot 格式, 打开 Teleplot 面板即可看曲线 */
            printf(">ax:%.2f\n>ay:%.2f\n>az:%.2f\n", ax, ay, az);
            printf(">gx:%.1f\n>gy:%.1f\n>gz:%.1f\n", gx, gy, gz);
        } else {
            ESP_LOGW(TAG, "读取失败");
        }

        vTaskDelay(pdMS_TO_TICKS(SAMPLE_MS));
    }
}

void imu_start(void)
{
    /* IMU 挂在共享 I2C 总线上 */
    i2c_bus_init((gpio_num_t)CONFIG_IMU_I2C_SDA, (gpio_num_t)CONFIG_IMU_I2C_SCL);

    xTaskCreate(imu_task, "imu", 4096, NULL, 3, NULL);
}
