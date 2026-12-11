/*
 * WS2812 呼吸灯模块
 *
 * 对外只暴露两个动作: 初始化、切到下一个颜色。
 * 颜色表、亮度计算、RMT 驱动全部藏在 .c 里, 其它模块不需要知道。
 */
#pragma once

#include <stdint.h>

#include "driver/gpio.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 初始化灯带并创建灯效任务。
 * gpio: 数据线引脚     count: 灯珠数量 */
void led_init(gpio_num_t gpio, uint32_t count);

/* 切换到下一个颜色(红→绿→蓝→黄→青→紫→红...) */
void led_cycle_color(void);

/* 当前颜色名, 用于日志 */
const char *led_color_name(void);

#ifdef __cplusplus
}
#endif
