/*
 * 网络对时 + 时间打印
 *
 * 前提: WiFi 已连上(有 IP), 否则 SNTP 发不出去。
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* 启动 SNTP 客户端并创建每秒打印时间的任务。
 * 应在拿到 IP 之后调用。 */
void ntp_time_start(void);

#ifdef __cplusplus
}
#endif
