/*
 * 片内温度传感器模块
 *
 * 注意: 测的是芯片裸片温度, 不是环境温度。
 * 空闲通常 25~45°C, 开 WiFi / 跑大计算会明显上升, 属正常现象。
 */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 启动周期采样任务, period_ms 为采样间隔 */
void temp_sensor_start(uint32_t period_ms);

#ifdef __cplusplus
}
#endif
