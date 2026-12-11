/*
 * 按键扫描 + 去抖 + 长按
 *
 * 用轮询而不是中断:
 *   - 机械按键抖动会产生大量中断
 *   - 20ms 扫一次, 人手按键(>100ms)绝不会漏
 *
 * 去抖: 连续 N 次读到与当前稳定状态不同的电平, 才确认状态翻转。
 * 短按: 松开时触发(按住时间 < 长按阈值)
 * 长按: 按住达到阈值立刻触发一次, 松开时不再算短按
 */
#include "button.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

#define SCAN_MS       20    /* 扫描周期 */
#define DEBOUNCE_N    3     /* 连续 3 次 = 60ms 内一致才算数 */
#define LONG_MS_DEF   2000  /* 默认长按阈值 */

static const char *TAG = "button";

static gpio_num_t s_gpio;
static void (*s_on_press)(void) = NULL;
static void (*s_on_long)(void) = NULL;
static uint32_t s_long_ms = LONG_MS_DEF;

void button_set_long_press(void (*on_long_press)(void), uint32_t hold_ms)
{
    s_on_long = on_long_press;
    s_long_ms = (hold_ms == 0) ? LONG_MS_DEF : hold_ms;
}

static void button_task(void *arg)
{
    (void)arg;

    bool stable_pressed = false;   /* 去抖后的稳定状态 */
    int  cnt = 0;                  /* 与稳定状态不同的连续次数 */
    TickType_t press_tick = 0;     /* 按下时刻 */
    bool long_fired = false;       /* 本次按压是否已触发长按 */

    while (true) {
        bool raw = (gpio_get_level(s_gpio) == 0);   /* 0 = 按下 */

        if (raw != stable_pressed) {
            if (++cnt >= DEBOUNCE_N) {
                stable_pressed = raw;
                cnt = 0;

                if (stable_pressed) {
                    /* 刚按下: 记录起点 */
                    press_tick = xTaskGetTickCount();
                    long_fired = false;
                } else {
                    /* 刚松开: 没触发过长按才算短按 */
                    if (!long_fired && s_on_press) {
                        s_on_press();
                    }
                }
            }
        } else {
            cnt = 0;
        }

        /* 按住期间检查是否达到长按阈值 */
        if (stable_pressed && !long_fired && s_on_long) {
            if ((xTaskGetTickCount() - press_tick) >= pdMS_TO_TICKS(s_long_ms)) {
                long_fired = true;
                ESP_LOGI(TAG, "长按触发");
                s_on_long();
            }
        }

        vTaskDelay(pdMS_TO_TICKS(SCAN_MS));
    }
}

void button_start(gpio_num_t gpio, void (*on_press)(void))
{
    s_gpio = gpio;
    s_on_press = on_press;

    /* 输入 + 内部上拉: 松开读到 1, 按下(接 GND)读到 0 */
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << gpio,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&io));

    xTaskCreate(button_task, "button", 2048, NULL, 5, NULL);
    ESP_LOGI(TAG, "按键就绪 (GPIO%d)", gpio);
}
