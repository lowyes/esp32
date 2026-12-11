/*
 * 按键模块
 *
 * 只做一件事: 检测到"短按"/"长按"时调用回调。
 * 它不知道按键是用来切颜色还是重新校准, 由调用者决定。
 *
 * 短按: 按下后松开, 且按住时间 < 长按阈值
 * 长按: 按住达到阈值时立刻触发(不必松开), 松开时不再触发短按
 */
#pragma once

#include <stdint.h>

#include "driver/gpio.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 启动按键扫描任务。
 * gpio:     按键引脚(低电平有效)
 * on_press: 短按回调, 在按键任务上下文执行, 不要在里面阻塞 */
void button_start(gpio_num_t gpio, void (*on_press)(void));

/* 设置长按回调。hold_ms 为触发长按所需按住时间(默认 2000ms)。
 * 必须在 button_start 之后调用; 不调用则没有长按功能。 */
void button_set_long_press(void (*on_long_press)(void), uint32_t hold_ms);

#ifdef __cplusplus
}
#endif
