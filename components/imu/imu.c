/*
 * BMI270 采样任务
 *
 * 注意: BMI270 不是"上电就能读"的芯片, 必须先把 8KB 配置固件写进芯片,
 * 否则 CHIP_ID 能读到但数据全是 0。bmi270_driver 已经替我们处理了配置上传,
 * 所以只需 create -> start -> 读数据。
 */
#include "imu.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "nvs.h"

#include "attitude.h"
#include "bmi270.h"
#include "i2c_bus.h"

#define SAMPLE_MS 20   /* 50Hz 采样 */

static const char *TAG = "imu";

/* ---- 陀螺仪零偏校准 ----
 * 静止时陀螺仪读数不是 0(通常 1~3 °/s), 开机采一段求平均作为 bias,
 * 之后每次读数减去它。 */
#define CALIB_SAMPLES           100     /* 采样个数 */
#define CALIB_INTERVAL_MS       10      /* 采样间隔, 100×10ms ≈ 1 秒 */
#define CALIB_MIN_VALID_RATIO   0.8f    /* 有效样本低于 80% 视为失败 */

static float s_gyro_bias[3] = { 0.0f, 0.0f, 0.0f };

/* 手动重校准请求: 由按键任务置位, 采样任务执行 */
static volatile bool s_recal_request = false;

void imu_recalibrate(void)
{
    s_recal_request = true;
}

/* 采集并计算零偏; 成功返回 ESP_OK 并写入 out[3] */
static esp_err_t gyro_calibrate(bmi270_handle_t *handle, float out[3])
{
    float sum[3] = { 0.0f, 0.0f, 0.0f };
    int valid = 0;

    ESP_LOGI(TAG, "校准陀螺仪零偏, 请保持静止约 1 秒...");

    for (int i = 0; i < CALIB_SAMPLES; i++) {
        float gx, gy, gz;
        if (bmi270_get_gyro_data(handle, &gx, &gy, &gz) == ESP_OK) {
            sum[0] += gx;
            sum[1] += gy;
            sum[2] += gz;
            valid++;
        }
        vTaskDelay(pdMS_TO_TICKS(CALIB_INTERVAL_MS));
    }

    if (valid < (int)(CALIB_SAMPLES * CALIB_MIN_VALID_RATIO)) {
        ESP_LOGE(TAG, "校准失败: 有效样本 %d/%d, 沿用 bias=0", valid, CALIB_SAMPLES);
        out[0] = out[1] = out[2] = 0.0f;
        return ESP_FAIL;
    }

    out[0] = sum[0] / valid;
    out[1] = sum[1] / valid;
    out[2] = sum[2] / valid;

    ESP_LOGI(TAG, "校准完成: bias = %.2f %.2f %.2f dps (有效样本 %d/%d)",
             out[0], out[1], out[2], valid, CALIB_SAMPLES);
    return ESP_OK;
}

/* ---- 校准结果持久化 ----
 * 存进 NVS: 三个 bias + 校准时的芯片温度。
 * 下次开机如果温度变化不超过阈值, 直接复用, 省掉 1 秒校准。 */
#define NVS_NS        "imu"
#define NVS_KEY_BIAS  "bias"
#define NVS_KEY_TEMP  "temp100"   /* 温度 ×100, 存成 int16 */

static bool calib_load(float out[3], float *temp_c)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) {
        return false;
    }

    size_t len = sizeof(float) * 3;
    esp_err_t eb = nvs_get_blob(h, NVS_KEY_BIAS, out, &len);
    int16_t t100 = 0;
    esp_err_t et = nvs_get_i16(h, NVS_KEY_TEMP, &t100);
    nvs_close(h);

    *temp_c = t100 / 100.0f;
    return (eb == ESP_OK && et == ESP_OK && len == sizeof(float) * 3);
}

static void calib_save(const float bias[3], float temp_c)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) {
        ESP_LOGW(TAG, "NVS 打开失败, 本次校准不保存");
        return;
    }
    nvs_set_blob(h, NVS_KEY_BIAS, bias, sizeof(float) * 3);
    nvs_set_i16(h, NVS_KEY_TEMP, (int16_t)(temp_c * 100.0f));
    nvs_commit(h);
    nvs_close(h);
}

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

    /* 温度不变就复用上次的校准结果, 否则重新校准并保存 */
    float saved_bias[3] = { 0.0f, 0.0f, 0.0f };
    float saved_temp = 0.0f;
    float now_temp = 0.0f;
    bool have_temp = (bmi270_get_temperature(handle, &now_temp) == ESP_OK);
    bool have_saved = calib_load(saved_bias, &saved_temp);

    if (have_saved && have_temp &&
        fabsf(now_temp - saved_temp) <= (float)CONFIG_IMU_CALIB_TEMP_DELTA_C) {
        memcpy(s_gyro_bias, saved_bias, sizeof(s_gyro_bias));
        ESP_LOGI(TAG, "温度未变 (当前 %.1f°C, 校准于 %.1f°C), 复用上次 bias = %.2f %.2f %.2f dps",
                 now_temp, saved_temp, s_gyro_bias[0], s_gyro_bias[1], s_gyro_bias[2]);
    } else {
        if (have_saved) {
            ESP_LOGI(TAG, "温度变化 %.1f°C 超过阈值 %d°C, 重新校准",
                     have_temp ? (now_temp - saved_temp) : 0.0f, CONFIG_IMU_CALIB_TEMP_DELTA_C);
        } else {
            ESP_LOGI(TAG, "没有历史校准数据, 执行首次校准");
        }
        if (gyro_calibrate(handle, s_gyro_bias) == ESP_OK &&
            bmi270_get_temperature(handle, &now_temp) == ESP_OK) {
            calib_save(s_gyro_bias, now_temp);
            ESP_LOGI(TAG, "校准结果已保存 (温度 %.1f°C)", now_temp);
        }
    }

    /* 姿态解算初始化: 假定此刻近似水平 */
    attitude_init();

    /* 3. 循环读取, 组件返回的已经是物理单位: g 和 dps(度/秒) */
    while (true) {
        /* 手动重校准: 以当前时刻为新的零点基准 */
        if (s_recal_request) {
            s_recal_request = false;
            ESP_LOGI(TAG, "收到手动重校准请求, 请保持静止...");
            if (gyro_calibrate(handle, s_gyro_bias) == ESP_OK) {
                float t = 0.0f;
                if (bmi270_get_temperature(handle, &t) == ESP_OK) {
                    calib_save(s_gyro_bias, t);
                }
                ESP_LOGI(TAG, "手动重校准完成, 已保存");
            }
        }

        float ax, ay, az, gx, gy, gz;

        if (bmi270_get_acce_data(handle, &ax, &ay, &az) == ESP_OK &&
            bmi270_get_gyro_data(handle, &gx, &gy, &gz) == ESP_OK) {

            /* 减去零偏 */
            gx -= s_gyro_bias[0];
            gy -= s_gyro_bias[1];
            gz -= s_gyro_bias[2];

            /* 姿态融合: 陀螺仪(deg/s) + 加速度(g) -> 四元数 -> 欧拉角 */
            attitude_update(gx, gy, gz, ax, ay, az, SAMPLE_MS / 1000.0f);

            float roll = 0, pitch = 0, yaw = 0;
            attitude_get_euler(&roll, &pitch, &yaw);

            /* 50Hz 全量打印会占满串口, 每 10 帧(5Hz)打一次 */
            static int log_cnt = 0;
            if (++log_cnt >= 10) {
                log_cnt = 0;
                ESP_LOGI(TAG, "acc %.2f %.2f %.2f | gyro %.1f %.1f %.1f | rpy %.1f %.1f %.1f",
                         ax, ay, az, gx, gy, gz, roll, pitch, yaw);
            }

            /* Teleplot: 角速度 + 姿态角 */
            printf(">ax:%.2f\n>ay:%.2f\n>az:%.2f\n", ax, ay, az);
            printf(">gx:%.1f\n>gy:%.1f\n>gz:%.1f\n", gx, gy, gz);
            printf(">roll:%.1f\n>pitch:%.1f\n>yaw:%.1f\n", roll, pitch, yaw);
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
