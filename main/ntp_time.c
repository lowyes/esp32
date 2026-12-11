/*
 * SNTP 对时 + 时间打印
 *
 * 芯片没有 RTC 电池, 上电时时间是 1970 年, 必须联网向 NTP 服务器校准。
 * 校准前 time() 返回的值很小, 用年份判断"是否已同步"。
 */
#include "ntp_time.h"

#include <stdlib.h>
#include <time.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_sntp.h"

static const char *TAG = "ntp";

/* SNTP 同步成功的回调(可选)。
 * 用 esp_sntp_set_time_sync_notification_cb() 注册。 */
static void on_time_synced(struct timeval *tv)
{
    ESP_LOGI(TAG, "SNTP 同步完成 (time_t=%lld)", (long long)tv->tv_sec);
}

static void time_task(void *arg)
{
    (void)arg;

    /* 东八区。POSIX 里符号是反的: UTC+8 要写 "CST-8"。
     * 不设这两行, 显示的时间会差 8 小时。 */
    setenv("TZ", "CST-8", 1);
    tzset();

    while (true) {
        time_t now = 0;
        struct tm tm_local;

        time(&now);
        localtime_r(&now, &tm_local);

        if (tm_local.tm_year > (2020 - 1900)) {   /* 已同步 */
            char buf[32];
            strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tm_local);
            ESP_LOGI(TAG, "网络时间: %s", buf);
        } else {
            ESP_LOGW(TAG, "时间未同步 (等待 SNTP)");
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

void ntp_time_start(void)
{
    esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
    /* 国内可用: ntp.aliyun.com / cn.pool.ntp.org / time.windows.com */
    esp_sntp_setservername(0, "ntp.aliyun.com");
    esp_sntp_set_time_sync_notification_cb(on_time_synced);
    esp_sntp_init();

    ESP_LOGI(TAG, "SNTP 已启动, 等待对时...");
    xTaskCreate(time_task, "time", 4096, NULL, 3, NULL);
}
