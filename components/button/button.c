/*
 * 按键扫描 + 去抖
 *
 * 用轮询而不是中断:
 *   - 机械按键抖动会产生大量中断
 *   - 20ms 扫一次, 人手按键(>100ms)绝不会漏
 *
 * 去抖规则: 连续 N 次读到低电平才算一次按下;
 * 按住不放时计数会涨到 4,5,6..., 不再等于 N, 所以只触发一次。
 */
#include "button.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

#define SCAN_MS    20   /* 扫描周期 */
#define DEBOUNCE_N 3    /* 连续 3 次 = 60ms 内都按下才算数 */

static const char *TAG = "button";

static gpio_num_t s_gpio;
static void (*s_on_press)(void) = NULL;

static void button_task(void *arg)
{
    (void)arg;

    /* stable_pressed: 去掉抖动后的"稳定状态"
     * cnt:            连续读到"与稳定状态不同"的次数
     *
     * 触发条件: 稳定状态从 松开 -> 按下 的那一刻。
     * 按住期间 raw 一直等于 stable_pressed, 计数持续清零, 不会重复触发。
     * 松开时的抖动也不会触发, 因为只有"变成按下"才回调。 */
    bool stable_pressed = false;
    int  cnt = 0;

    while (true) {
        bool raw = (gpio_get_level(s_gpio) == 0);   /* 0 = 按下 */

        if (raw != stable_pressed) {
            if (++cnt >= DEBOUNCE_N) {
                stable_pressed = raw;   /* 连续 N 次一致, 确认状态翻转 */
                cnt = 0;
                if (stable_pressed && s_on_press) {
                    s_on_press();       /* 只在"按下"边沿触发一次 */
                }
            }
        } else {
            cnt = 0;                    /* 状态没变, 抖动不算数 */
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

    // BaseType_t xTaskCreate( TaskFunction_t pxTaskCode,
    //                         const char * const pcName, /*lint !e971 Unqualified char types are allowed for strings and single characters only. */
    //                         const configSTACK_DEPTH_TYPE usStackDepth,
    //                         void * const pvParameters,
    //                         UBaseType_t uxPriority,
    //                         TaskHandle_t * const pxCreatedTask ) PRIVILEGED_FUNCTION
    // {
    ESP_LOGI(TAG, "按键就绪 (GPIO%d)", gpio);
}
