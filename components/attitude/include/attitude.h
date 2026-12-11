/*
 * 姿态解算（Mahony 互补滤波）
 *
 * 输入: 陀螺仪角速度 + 加速度计重力方向
 * 输出: 四元数 / 欧拉角 (roll, pitch, yaw)
 *
 * 说明:
 *   - 陀螺仪单位是 deg/s, 函数内部会转 rad/s
 *   - 加速度单位任意(内部归一化), 传入 g 或 m/s^2 都可以
 *   - 没有磁力计时 yaw 会缓慢漂移, roll/pitch 稳定
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* 复位姿态为单位四元数, 需在姿态大致水平时调用效果最好 */
void attitude_init(void);

/* 更新一次。dt 为距上次调用的秒数(例如 50Hz 填 0.02)。
 * gyro: deg/s, accel: 任意单位(通常为 g) */
void attitude_update(float gx, float gy, float gz,
                     float ax, float ay, float az,
                     float dt);

/* 取四元数 {w, x, y, z} */
void attitude_get_quat(float q[4]);

/* 取欧拉角, 单位: 度 */
void attitude_get_euler(float *roll, float *pitch, float *yaw);

#ifdef __cplusplus
}
#endif
