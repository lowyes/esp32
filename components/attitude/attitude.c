/*
 * Mahony 姿态融合（纯 IMU 版本，无磁力计）
 *
 * 原理:
 *   陀螺仪积分得到短期精确的姿态，但会漂移；
 *   加速度计测重力方向，长期准确但抖动大。
 *   用加速度计测到的"重力方向"和四元数推算的"重力方向"做叉积，
 *   得到误差向量，再用它去修正陀螺仪的角速度（比例项 Kp）。
 *
 * 参考: Mahony et al., "Nonlinear Complementary Filters on the
 *       Special Orthogonal Group", 2008
 */
#include "attitude.h"

#include <math.h>

/* 融合增益。Kp 越大越跟随加速度计(更稳但更抖), 越小越信任陀螺仪(更顺但更漂) */
#define TWO_KP   (2.0f * 0.5f)
/* 积分增益: 用于在线估计残余零偏。我们已经做过零偏校准, 这里给 0 避免振荡 */
#define TWO_KI   (2.0f * 0.0f)

#define DEG2RAD  (3.14159265f / 180.0f)
#define RAD2DEG  (180.0f / 3.14159265f)

static float s_q[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
static float s_integral[3] = { 0.0f, 0.0f, 0.0f };

void attitude_init(void)
{
    s_q[0] = 1.0f;
    s_q[1] = 0.0f;
    s_q[2] = 0.0f;
    s_q[3] = 0.0f;
    s_integral[0] = s_integral[1] = s_integral[2] = 0.0f;
}

static float inv_sqrt(float x)
{
    /* 快速平方根倒数 + 一次牛顿迭代, 精度足够且比 1/sqrtf 快 */
    float y = 1.0f / sqrtf(x);
    return y;
}

static void quat_normalize(float q[4])
{
    float n = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (n < 1e-6f) {
        return;
    }
    q[0] /= n;
    q[1] /= n;
    q[2] /= n;
    q[3] /= n;
}

void attitude_update(float gx, float gy, float gz,
                     float ax, float ay, float az,
                     float dt)
{
    /* 陀螺仪 deg/s -> rad/s */
    gx *= DEG2RAD;
    gy *= DEG2RAD;
    gz *= DEG2RAD;

    if (!(ax == 0.0f && ay == 0.0f && az == 0.0f)) {
        /* 加速度归一化 */
        float recip = inv_sqrt(ax * ax + ay * ay + az * az);
        ax *= recip;
        ay *= recip;
        az *= recip;

        float q0 = s_q[0], q1 = s_q[1], q2 = s_q[2], q3 = s_q[3];

        /* 由四元数推算的"重力方向" */
        float halfvx = q1 * q3 - q0 * q2;
        float halfvy = q0 * q1 + q2 * q3;
        float halfvz = q0 * q0 - 0.5f + q3 * q3;

        /* 测量方向与推算方向的叉积 = 误差 */
        float halfex = (ay * halfvz - az * halfvy);
        float halfey = (az * halfvx - ax * halfvz);
        float halfez = (ax * halfvy - ay * halfvx);

        /* 积分项(当前 Ki=0, 保留结构便于以后调参) */
        if (TWO_KI > 0.0f) {
            s_integral[0] += TWO_KI * halfex * dt;
            s_integral[1] += TWO_KI * halfey * dt;
            s_integral[2] += TWO_KI * halfez * dt;
            gx += s_integral[0];
            gy += s_integral[1];
            gz += s_integral[2];
        }

        /* 比例反馈: 用误差修正角速度 */
        gx += TWO_KP * halfex;
        gy += TWO_KP * halfey;
        gz += TWO_KP * halfez;
    }

    /* 一阶龙格库塔积分四元数 */
    float qa = s_q[0], qb = s_q[1], qc = s_q[2];
    s_q[0] += (-qb * gx - qc * gy - s_q[3] * gz) * 0.5f * dt;
    s_q[1] += ( qa * gx + qc * gz - s_q[3] * gy) * 0.5f * dt;
    s_q[2] += ( qa * gy - qb * gz + s_q[3] * gx) * 0.5f * dt;
    s_q[3] += ( qa * gz + qb * gy - qc * gx) * 0.5f * dt;

    quat_normalize(s_q);
}

void attitude_get_quat(float q[4])
{
    for (int i = 0; i < 4; i++) {
        q[i] = s_q[i];
    }
}

void attitude_get_euler(float *roll, float *pitch, float *yaw)
{
    float w = s_q[0], x = s_q[1], y = s_q[2], z = s_q[3];

    *roll  = atan2f(2.0f * (w * x + y * z), 1.0f - 2.0f * (x * x + y * y)) * RAD2DEG;
    *pitch = asinf(2.0f * (w * y - z * x)) * RAD2DEG;
    *yaw   = atan2f(2.0f * (w * z + x * y), 1.0f - 2.0f * (y * y + z * z)) * RAD2DEG;
}
