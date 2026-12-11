/*
 * 按键模块
 *
 * 只做一件事: 检测到"按下"(带去抖)时调用回调。
 * 它不知道按键是用来切颜色还是开关机, 由调用者决定。
 */
#pragma once

#include "driver/gpio.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 启动按键扫描任务。
 * gpio:     按键引脚(低电平有效)
 * on_press: 确认按下时调用, 在按键任务上下文执行, 不要在里面阻塞 */
void button_start(gpio_num_t gpio, void (*on_press)(void));

#ifdef __cplusplus
}
#endif
