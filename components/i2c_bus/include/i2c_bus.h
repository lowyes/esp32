/*
 * I2C 总线管理（共享资源）
 *
 * 一条 I2C 总线可以挂多个设备（IMU、OLED、EEPROM...），
 * 总线只初始化一次，各设备自己 add_device。
 */
#pragma once

#include "driver/gpio.h"
#include "driver/i2c_master.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 初始化总线（重复调用会被忽略） */
void i2c_bus_init(gpio_num_t sda, gpio_num_t scl);

/* 扫描总线上所有应答的设备地址, 排查接线用 */
void i2c_bus_scan(void);

/* 拿总线句柄给设备用 */
i2c_master_bus_handle_t i2c_bus_get(void);

#ifdef __cplusplus
}
#endif
