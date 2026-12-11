/*
 * WS2812 呼吸灯实现
 *
 * 呼吸曲线: brightness = ((1 - cos(2π·phase)) / 2)²
 *   1-cos   : 0→2 之间平滑往返
 *   /2      : 归一到 0~1
 *   平方    : 伽马校正(人眼对亮度非线性, 不校正会觉得"亮太久、暗太短")
 */
#include "led.h"

#include <math.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "led_strip.h"

#define BREATH_PERIOD_MS 2400   /* 一次完整呼吸的周期 */
#define BREATH_STEP_MS   25     /* 刷新间隔, 约 40 FPS */
#define TWO_PI           6.28318530718f

static const char *TAG = "led";

typedef struct {
    const char *name;
    uint8_t r, g, b;
} rgb_color_t;

static const rgb_color_t COLORS[] = {
    { "红", 255, 0, 0 },
    { "绿", 0, 255, 0 },
    { "蓝", 0, 0, 255 },
    { "黄", 255, 255, 0 },
    { "青", 0, 255, 255 },
    { "紫", 255, 0, 255 },
};
#define COLOR_COUNT (sizeof(COLORS) / sizeof(COLORS[0]))

static led_strip_handle_t s_strip = NULL;
/* volatile: 被按键任务(调用 led_cycle_color)写, 被灯效任务读 */
static volatile int s_color_idx = 0;

/* 灯效任务: 每 25ms 刷新一次亮度 */
static void led_task(void *arg)
{
    (void)arg;
    int last_idx = -1;

    while (true) {
        int idx = s_color_idx;
        if (idx != last_idx) {
            last_idx = idx;
            ESP_LOGI(TAG, "切换颜色: %s", COLORS[idx].name);
        }

        /* 用绝对时间算相位: 任务被抢占后相位依然连续, 不会跑偏 */
        int64_t now_ms = esp_timer_get_time() / 1000;
        float phase = (float)(now_ms % BREATH_PERIOD_MS) / BREATH_PERIOD_MS;

        float breath = (1.0f - cosf(TWO_PI * phase)) * 0.5f;
        breath *= breath;   /* 伽马校正 */

        const rgb_color_t *c = &COLORS[idx];
        led_strip_set_pixel(s_strip, 0,
                            (uint8_t)(c->r * breath),
                            (uint8_t)(c->g * breath),
                            (uint8_t)(c->b * breath));
        led_strip_refresh(s_strip);   /* 真正把波形发给灯珠 */

        vTaskDelay(pdMS_TO_TICKS(BREATH_STEP_MS));
    }
}

void led_init(gpio_num_t gpio, uint32_t count)
{
    /* RMT 分辨率 10MHz = 每 tick 0.1µs。
     * WS2812 的 0.4µs / 0.8µs 正好是 4 / 8 个 tick, 容差 ±150ns 能表达 */
    led_strip_config_t strip_cfg = {
        .strip_gpio_num = gpio,
        .max_leds = count,
    };
    led_strip_rmt_config_t rmt_cfg = {
        .resolution_hz = 10 * 1000 * 1000,
    };

    ESP_ERROR_CHECK(led_strip_new_rmt_device(&strip_cfg, &rmt_cfg, &s_strip));

    xTaskCreate(led_task, "led", 4096, NULL, 4, NULL);
    ESP_LOGI(TAG, "灯带就绪 (GPIO%d, %lu 颗)", gpio, (unsigned long)count);
}

void led_cycle_color(void)
{
    s_color_idx = (s_color_idx + 1) % COLOR_COUNT;
}

const char *led_color_name(void)
{
    return COLORS[s_color_idx].name;
}
