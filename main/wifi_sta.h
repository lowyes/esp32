/*
 * WiFi Station 模式连接
 *
 * 流程: 初始化 netif/事件循环 -> 配置 STA -> esp_wifi_start()
 *        -> 收到 WIFI_EVENT_STA_START 后 esp_wifi_connect()
 *        -> 收到 IP_EVENT_STA_GOT_IP 后置位 WIFI_CONNECTED_BIT
 *
 * 断线会自动重连, 超过 MAX_RETRY 次后置位 WIFI_FAIL_BIT。
 */
#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 阻塞直到连上或失败, 返回 true = 已拿到 IP */
bool wifi_sta_connect(void);

/* 是否已连接(可在别处查询) */
bool wifi_sta_is_connected(void);

#ifdef __cplusplus
}
#endif
