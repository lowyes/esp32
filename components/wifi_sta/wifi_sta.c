/*
 * WiFi Station 模式连接实现
 *
 * 设计要点:
 *   1. 事件回调里只做"标记", 不做耗时操作(回调跑在系统事件任务里)
 *   2. 用事件组把"异步事件"变成"同步等待", 调用方写起来像阻塞 API
 *   3. 断线自动重连, 有次数上限, 避免密码错了无限重试
 */
#include "wifi_sta.h"

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"

static const char *TAG = "wifi";

/* 事件组位定义 */
#define WIFI_CONNECTED_BIT BIT0   /* 已拿到 IP */
#define WIFI_FAIL_BIT      BIT1   /* 重试次数用尽 */

#define MAX_RETRY 5               /* 断线后最多重连几次 */

static EventGroupHandle_t s_wifi_events;
static volatile bool      s_connected = false;
static int                s_retry = 0;

/*
 * WiFi/IP 事件回调。
 * 注意: 这个函数运行在系统事件任务(event task)的上下文里,
 * 所以只能做标记、打日志这类短操作, 不能 vTaskDelay / 长时间阻塞。
 */
static void wifi_event_handler(void *arg, esp_event_base_t base,
                               int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        /* 驱动启动完成, 这时才能发起连接 */
        esp_wifi_connect();

    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        s_connected = false;
        if (s_retry < MAX_RETRY) {
            s_retry++;
            ESP_LOGW(TAG, "连接断开, 第 %d/%d 次重试", s_retry, MAX_RETRY);
            esp_wifi_connect();
        } else {
            ESP_LOGE(TAG, "重试 %d 次仍失败, 检查 SSID/密码/信号", MAX_RETRY);
            xEventGroupSetBits(s_wifi_events, WIFI_FAIL_BIT);
        }

    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)data;
        ESP_LOGI(TAG, "已连接, IP: " IPSTR, IP2STR(&event->ip_info.ip));
        s_retry = 0;
        s_connected = true;
        xEventGroupSetBits(s_wifi_events, WIFI_CONNECTED_BIT);
    }
}

bool wifi_sta_connect(void)
{
    s_wifi_events = xEventGroupCreate();

    /* 1. 网络接口 + 默认事件循环(整个系统只需要一次) */
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    /* 2. 创建 STA 网络接口(相当于"一块网卡") */
    esp_netif_create_default_wifi_sta();

    /* 3. 初始化 WiFi 驱动 */
    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_cfg));

    /* 4. 注册事件回调。
     * 用 esp_event_handler_instance_register 而不是 esp_event_handler_register;
     * 后者在 IDF 5.x 里已标记为 deprecated。 */
    esp_event_handler_instance_t inst_wifi, inst_ip;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL, &inst_wifi));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL, &inst_ip));

    /* 5. 填账号密码。
     * SSID/密码来自 menuconfig (Kconfig.projbuild 里定义的 CONFIG_WIFI_SSID /
     * CONFIG_WIFI_PASSWORD), 不写死在源码里, 也不会进 git。 */
    wifi_config_t wifi_cfg = { 0 };
    strncpy((char *)wifi_cfg.sta.ssid,     CONFIG_WIFI_SSID,     sizeof(wifi_cfg.sta.ssid) - 1);
    strncpy((char *)wifi_cfg.sta.password, CONFIG_WIFI_PASSWORD, sizeof(wifi_cfg.sta.password) - 1);
    /* 至少要求 WPA2, 如果是开放网络(无密码)可以改成 WIFI_AUTH_OPEN */
    wifi_cfg.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    wifi_cfg.sta.pmf_cfg.capable    = true;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_cfg));

    ESP_LOGI(TAG, "正在连接 \"%s\" ...", CONFIG_WIFI_SSID);
    ESP_ERROR_CHECK(esp_wifi_start());   /* 触发 WIFI_EVENT_STA_START */

    /* 6. 在这里"阻塞"等待, 直到连上或失败。
     * 实际上任务是被挂起的, 不占 CPU。 */
    EventBits_t bits = xEventGroupWaitBits(
        s_wifi_events,
        WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
        pdFALSE,        /* 不清除位 */
        pdFALSE,        /* 任一位满足即可 */
        portMAX_DELAY); /* 一直等 */

    return (bits & WIFI_CONNECTED_BIT) != 0;
}

bool wifi_sta_is_connected(void)
{
    return s_connected;
}
