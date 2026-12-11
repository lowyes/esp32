/*
 * BMI270 六轴 IMU（陀螺仪 + 加速度计）
 *
 * 基于裁剪自 espressif/bmi270 1.1.0 的驱动:
 *   - 内部自动上传 BMI270 所需的 8KB 配置固件
 *   - I2C 接口, 默认地址 0x68(SDO 接地) / 0x69(SDO 接高)
 *   - SPI 暂不支持
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* 初始化 I2C 总线并创建采样任务（不会阻塞） */
void imu_start(void);

/* 请求重新校准陀螺仪零偏（异步，在下一次采样时执行）。
 * 以调用时刻的静止状态作为新基准，并写入 NVS。 */
void imu_recalibrate(void);

#ifdef __cplusplus
}
#endif
