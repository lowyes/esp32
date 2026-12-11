/*
 * ============================================================================
 * ESP32-S3 主程序 —— 只负责"接线"
 * ============================================================================
 *
 * 各模块职责:
 *   led.c           WS2812 呼吸灯 + 颜色表
 *   button.c        BOOT 键扫描 + 去抖, 按下时回调
 *   temp_sensor.c   片内温度周期采样
 *   wifi_sta.c      WiFi Station 连接(事件组同步等待)
 *   ntp_time.c      SNTP 对时 + 打印时间
 *
 * 模块之间不互相调用, 全部由 main.c 组合:
 *   按键按下  → main 提供的回调 → led_cycle_color()
 *   WiFi 连上 → main 判断 → ntp_time_start()
 */
#include "esp_log.h"
#include "nvs_flash.h"

#include "button.h"
#include "imu.h"
#include "led.h"
#include "ntp_time.h"
#include "temp_sensor.h"
#include "wifi_sta.h"

#define LED_COUNT       1
#define TEMP_PERIOD_MS  1000

static const char *TAG = "app";

/* 按键回调: 只做一件事, 保持简短。
 * 它在按键任务上下文执行, 不能阻塞。 */
static void on_boot_pressed(void)
{
    led_cycle_color();
}

/* 长按 BOOT 2 秒: 以当前时刻为新的零点基准, 重新校准陀螺仪 */
static void on_boot_long_pressed(void)
{
    imu_recalibrate();
}

/* NVS 是 Flash 上的键值存储区。
 * WiFi 驱动要把射频校准数据存进去, 所以必须在 esp_wifi_init() 之前初始化。
 * 分区被改过或数据版本不匹配时, 返回错误码, 擦掉重来即可。 */
static void nvs_init(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
}

void app_main(void)
{
    ESP_LOGI(TAG, "ESP32-S3 RGB 呼吸灯启动 (RGB=GPIO%d, BOOT=GPIO%d)",
             CONFIG_RGB_LED_GPIO, CONFIG_BOOT_BUTTON_GPIO);

    nvs_init();

    /* 外设: 先让灯、按键、温度跑起来, WiFi 连接期间也照常工作 */
    led_init((gpio_num_t)CONFIG_RGB_LED_GPIO, LED_COUNT);
    button_start((gpio_num_t)CONFIG_BOOT_BUTTON_GPIO, on_boot_pressed);
    button_set_long_press(on_boot_long_pressed, 2000);   /* 长按 2 秒重校准 */
    temp_sensor_start(TEMP_PERIOD_MS);

    /* 联网: 由 CONFIG_APP_ENABLE_WIFI 控制。
     * 关掉时整个网络部分不参与运行, 只保留灯/按键/温度。 */
#if CONFIG_APP_ENABLE_WIFI
    if (wifi_sta_connect()) {
        ntp_time_start();
    } else {
        ESP_LOGE(TAG, "WiFi 未连接, 跳过对时 (检查 menuconfig 里的 SSID/密码)");
    }
#else
    ESP_LOGI(TAG, "WiFi 未启用 (menuconfig → Project configuration → 启动时连接 WiFi)");
#endif

    /* IMU: 由 CONFIG_APP_ENABLE_IMU 控制, 默认关闭(没接传感器时不跑) */
#if CONFIG_APP_ENABLE_IMU
    imu_start();
#else
    ESP_LOGI(TAG, "IMU 未启用 (menuconfig → Project configuration → 启动 BMI270)");
#endif
}
