/*
 * ============================================================================
 * ESP32-S3 RGB 呼吸灯 + 片内温度打印
 * ============================================================================
 *
 * 硬件: ESP32-S3-WROOM-1-N16R8 (16MB Flash + 8MB Octal PSRAM)
 * 板载: WS2812 单灯珠接 GPIO48, BOOT 按键接 GPIO0
 *
 * 功能:
 *   1. RGB 灯做呼吸效果(亮度按余弦曲线变化, 暗->亮->暗循环)
 *   2. 按 BOOT 键在 红/绿/蓝/黄/青/紫 之间循环切换
 *   3. 串口(115200,8N1)每秒打印一次芯片内部温度传感器的读数
 *
 * 引脚可在 menuconfig -> "Project configuration" 里修改。
 *
 * ---------------------------------------------------------------------------
 * 程序结构 (ESP-IDF 应用没有 main(), 入口是 app_main)
 * ---------------------------------------------------------------------------
 *   app_main()                      ← 由 IDF 的 main_task 调用, 只负责初始化
 *     ├─ 初始化 RMT + WS2812 驱动
 *     └─ 创建 3 个 FreeRTOS 任务, 然后 app_main 返回
 *          ├─ led_task    呼吸灯,   40 FPS,    优先级 4
 *          ├─ button_task 扫描按键, 50 Hz,     优先级 5 (最高, 保证按键不丢)
 *          └─ temp_task   读温度,   1 Hz,      优先级 3
 *
 *   三个任务由 FreeRTOS 调度器轮流执行, 互不阻塞, 所以 app_main 结束后
 *   灯照样呼吸、温度照样打印。
 */
#include <math.h>      /* cosf() 计算呼吸曲线 */
#include <stdint.h>    /* uint8_t 等定长整数类型 */

#include "freertos/FreeRTOS.h"           /* FreeRTOS 基础类型/宏 */
#include "freertos/task.h"               /* xTaskCreate, vTaskDelay, pdMS_TO_TICKS */
#include "driver/gpio.h"                 /* GPIO 配置与电平读取 */
#include "driver/temperature_sensor.h"   /* 片内温度传感器驱动 */
#include "esp_err.h"                     /* ESP_OK / ESP_ERROR_CHECK */
#include "esp_log.h"                     /* ESP_LOGI 等日志宏 */
#include "esp_timer.h"                   /* esp_timer_get_time() 微秒级计时 */
#include "led_strip.h"                   /* led_strip 组件 (WS2812 驱动) */

/* ---------------------------------------------------------------------------
 * 可调参数
 * ------------------------------------------------------------------------ */

/* 灯珠数量: 开发板只有一颗 WS2812, 串联更大的灯带时改这里 */
#define LED_COUNT         1

/* 一次完整呼吸的周期(毫秒)。改小 = 呼吸更快, 改大 = 更慢更舒缓 */
#define BREATH_PERIOD_MS  2400

/* 刷新间隔(毫秒)。25ms ≈ 40 FPS, 人眼看起来是连续的;
 * 调太小会浪费 CPU 和 RMT 带宽, 调太大(>50ms)会看到台阶感 */
#define BREATH_STEP_MS    25

/* 按键扫描周期(毫秒)。20ms 扫一次, 既够快又几乎不占 CPU */
#define BUTTON_SCAN_MS    20

/* 去抖: 连续 N 次都读到低电平才认为按键真的按下。
 * 3 次 × 20ms = 60ms, 能滤掉机械按键抖动(通常 <20ms) */
#define BUTTON_DEBOUNCE_N 3

/* 2π, 用来把 [0,1) 的相位映射到一个完整余弦周期 */
#define TWO_PI 6.28318530718f

/* 日志标签: 串口输出里 "I (739) rgb-breath:" 中间那个名字 */
static const char *TAG = "rgb-breath";

/* ---------------------------------------------------------------------------
 * 颜色表
 * ------------------------------------------------------------------------ */

/* 一种颜色 = 名字(用于日志) + RGB 三通道亮度(0~255) */
typedef struct {
    const char *name;
    uint8_t r, g, b;
} rgb_color_t;

/* 按 BOOT 键时, 按这个数组的顺序依次切换 */
static const rgb_color_t COLORS[] = {
    { "红", 255, 0, 0 },
    { "绿", 0, 255, 0 },
    { "蓝", 0, 0, 255 },
    { "黄", 255, 255, 0 },
    { "青", 0, 255, 255 },
    { "紫", 255, 0, 255 },
};

/* 数组元素个数 = 总字节数 / 单个元素字节数, 加一种颜色不用改别的地方 */
#define COLOR_COUNT (sizeof(COLORS) / sizeof(COLORS[0]))

/* ---------------------------------------------------------------------------
 * 任务间共享的状态
 * ------------------------------------------------------------------------ */

/* 当前颜色下标。
 * volatile 告诉编译器: 这个变量会被别的任务/中断改, 每次读都必须真的从
 * 内存读, 不能缓存到寄存器里优化掉。
 * (int 是 32 位对齐读写, 在 ESP32 上是原子的, 所以不需要加锁) */
static volatile int s_color_idx = 0;

/* ===========================================================================
 * 任务 1: 呼吸灯
 * ===========================================================================
 *
 * 呼吸曲线: brightness = ((1 - cos(2π·phase)) / 2)²
 *
 *   1 - cos(θ)  : 在 0~2 之间平滑往返, 起点 = 0(最暗), 中点 = 最大
 *   除以 2      : 归一到 0~1
 *   再平方      : 伽马校正。人眼对亮度的感知是非线性的(近似 2.2 次方),
 *                 直接线性变化会觉得"亮得太久、暗得太短",
 *                 平方之后视觉上才是均匀的呼吸感。
 *
 * 参数 arg: app_main 创建任务时传入的 led_strip_handle_t
 */
static void led_task(void *arg)
{
    led_strip_handle_t strip = (led_strip_handle_t)arg;
    int last_idx = -1;   /* 上次的颜色下标, 用来只在"变化时"打一次日志 */

    while (true) {
        /* --- 1. 取当前颜色 --- */
        int idx = s_color_idx;          /* 读一次就够了, 避免循环里被改 */
        if (idx != last_idx) {          /* 颜色变了就打日志(不用每帧都打) */
            last_idx = idx;
            ESP_LOGI(TAG, "切换颜色: %s", COLORS[idx].name);
        }

        /* --- 2. 计算呼吸系数 --- */
        /* esp_timer_get_time() 返回开机以来的微秒数; /1000 得毫秒。
         * 用绝对时间而不是"累加计数器", 好处是任务被延迟/抢占后
         * 相位依然连续, 不会跑偏。 */
        int64_t now_ms = esp_timer_get_time() / 1000;

        /* 对周期取模, 得到当前处在呼吸周期的哪个位置, 再归一化到 [0,1) */
        float phase = (float)(now_ms % BREATH_PERIOD_MS) / BREATH_PERIOD_MS;

        /* 余弦曲线: phase=0 时最暗, phase=0.5 时最亮 */
        float breath = (1.0f - cosf(TWO_PI * phase)) * 0.5f;

        /* 伽马校正, 让亮暗过渡看起来均匀 */
        breath *= breath;

        /* --- 3. 把颜色乘以亮度系数写进灯珠 --- */
        const rgb_color_t *c = &COLORS[idx];
        led_strip_set_pixel(strip, 0,
                            (uint8_t)(c->r * breath),   /* R × 亮度 */
                            (uint8_t)(c->g * breath),   /* G × 亮度 */
                            (uint8_t)(c->b * breath));  /* B × 亮度 */

        /* set_pixel 只改了内存缓冲区, refresh 才真正通过 RMT 发波形到灯珠。
         * 一次 refresh 会把这颗灯珠的 24bit 数据按 WS2812 时序打出去。 */
        led_strip_refresh(strip);

        /* --- 4. 让出 CPU --- */
        /* 延时期间本任务不进调度, 其它任务(按键/温度)得以运行。
         * pdMS_TO_TICKS 把毫秒换算成 FreeRTOS 的系统节拍数。 */
        vTaskDelay(pdMS_TO_TICKS(BREATH_STEP_MS));
    }
}

/* ===========================================================================
 * 任务 2: BOOT 按键扫描
 * ===========================================================================
 *
 * 用轮询而不是 GPIO 中断, 原因:
 *   - BOOT 键是机械按键, 抖动会产生大量中断
 *   - 20ms 轮询一次, 人手按键(>100ms)绝不会漏
 *   - 代码简单, 不需要处理中断上下文里不能做的事
 *
 * 去抖逻辑: 只有连续 3 次读到低电平才认一次"按下", 然后一直等到松开
 * (读到高电平)才把计数清零, 所以按住不放只会切换一次颜色。
 *
 * 参数 arg: 未使用
 */
static void button_task(void *arg)
{
    (void)arg;   /* 显式标记参数未使用, 避免编译器告警 */

    /* GPIO 配置: 输入 + 内部上拉。
     * BOOT 键一端接 GPIO0, 另一端接 GND, 所以:
     *   松开 -> 上拉电阻把电平拉高 -> 读到 1
     *   按下 -> 直接接 GND          -> 读到 0
     * 上拉是必须的, 否则松开时引脚是"悬空", 电平随机。 */
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << CONFIG_BOOT_BUTTON_GPIO,  /* 要配置哪一位(1ULL 保证 64 位不溢出) */
        .mode = GPIO_MODE_INPUT,                          /* 输入模式 */
        .pull_up_en = GPIO_PULLUP_ENABLE,                 /* 打开内部上拉 */
        .pull_down_en = GPIO_PULLDOWN_DISABLE,            /* 不需要下拉 */
        .intr_type = GPIO_INTR_DISABLE,                   /* 轮询, 不用中断 */
    };
    ESP_ERROR_CHECK(gpio_config(&io));   /* 配置失败会打印错误并 abort */

    int pressed_count = 0;   /* 连续读到低电平的次数 */

    while (true) {
        if (gpio_get_level(CONFIG_BOOT_BUTTON_GPIO) == 0) {
            /* 读到低电平: 计数 +1。等于 3 的那一次才触发换色,
             * 之后继续按住会变成 4,5,6..., 不再等于 3, 所以只触发一次 */
            if (++pressed_count == BUTTON_DEBOUNCE_N) {
                s_color_idx = (s_color_idx + 1) % COLOR_COUNT;  /* 循环切换 */
            }
        } else {
            /* 读到高电平: 按键松开, 重新开始计数 */
            pressed_count = 0;
        }
        vTaskDelay(pdMS_TO_TICKS(BUTTON_SCAN_MS));
    }
}

/* ===========================================================================
 * 任务 3: 片内温度
 * ===========================================================================
 *
 * ESP32 芯片内部有一个温度传感器, 测的是"芯片裸片"温度, 不是环境温度。
 * 空闲时一般 25~45°C, 跑 WiFi/大计算时会明显升高, 这都正常。
 * 精度约 ±1°C, 分辨率约 0.5°C, 所以读数经常几秒都不变。
 *
 * 参数 arg: 未使用
 */
static void temp_task(void *arg)
{
    (void)arg;

    temperature_sensor_handle_t sensor = NULL;

    /* 配置测量范围 -10~80°C。范围越窄精度越高;
     * 这个范围足够覆盖室温到满载, 超出范围会报错而不是瞎猜。
     * TEMPERATURE_SENSOR_CONFIG_DEFAULT(min, max) 是个宏, 会填好
     * 采样率、量程等字段。 */
    temperature_sensor_config_t cfg = TEMPERATURE_SENSOR_CONFIG_DEFAULT(-10, 80);
    ESP_ERROR_CHECK(temperature_sensor_install(&cfg, &sensor));  /* 安装驱动 */
    ESP_ERROR_CHECK(temperature_sensor_enable(sensor));          /* 启动传感器 */

    float celsius = 0;
    while (true) {
        /* 读取一次温度。ESP_ERROR_CHECK 保证失败时立刻暴露问题
         * (但是注意: 在循环里用它会因一次瞬时失败而重启整机,
         *  量产代码建议改成打日志 + 重试) */
        ESP_ERROR_CHECK(temperature_sensor_get_celsius(sensor, &celsius));

        /* 打印到串口: I (毫秒) rgb-breath: 芯片温度: 27.4 °C */
        ESP_LOGI(TAG, "芯片温度: %.1f °C", celsius);

        vTaskDelay(pdMS_TO_TICKS(1000));   /* 1 秒采一次, 够用且不占 CPU */
    }
}

/* ===========================================================================
 * 入口函数
 * ===========================================================================
 *
 * ESP-IDF 里没有 main()。真正的 main 在框架内部
 * (components/esp_system/port/cpu_start.c), 它初始化完系统后创建 main_task,
 * main_task 再调用这里的 app_main()。
 *
 * 注意: app_main 返回 ≠ 程序结束。返回后 main_task 自己退出,
 * 但我们创建的三个任务还在跑, 灯和温度照常工作。
 */
void app_main(void)
{
    /* 开机日志: 把当前编译进去的引脚配置打出来, 方便排查板子型号不对的问题 */
    ESP_LOGI(TAG, "ESP32-S3 RGB 呼吸灯启动 (RGB=GPIO%d, BOOT=GPIO%d)",
             CONFIG_RGB_LED_GPIO, CONFIG_BOOT_BUTTON_GPIO);

    /* --- 初始化 WS2812 (通过 RMT 外设驱动) ---
     *
     * WS2812 的协议很挑剔: 一位数据靠"高电平持续多久"区分,
     * 0.4µs 高 = 0, 0.8µs 高 = 1, 容差只有 ±150ns。
     * 软件翻转 GPIO 会被中断打断导致时序崩掉, 所以用 RMT 硬件外设:
     * 它按预设的"脉冲序列"自动输出波形, 不需要 CPU 参与。 */

    led_strip_config_t strip_cfg = {
        .strip_gpio_num = CONFIG_RGB_LED_GPIO,  /* 数据线接哪个 GPIO (默认 48) */
        .max_leds = LED_COUNT,                  /* 灯珠数量 */
        /* .led_model 未写 = 0 = WS2812, 正好是默认值 */
    };

    led_strip_rmt_config_t rmt_cfg = {
        /* RMT 计时分辨率 10MHz = 每 tick 0.1µs。
         * 0.4µs 就是 4 个 tick, 0.8µs 就是 8 个 tick, 精度足够。
         * 调低(如 1MHz)会让 150ns 的容差无法表达, 灯会乱闪。 */
        .resolution_hz = 10 * 1000 * 1000,
    };

    led_strip_handle_t strip = NULL;
    /* 创建驱动实例: 内部会申请 RMT 通道 + 编码器, 失败则 abort */
    ESP_ERROR_CHECK(led_strip_new_rmt_device(&strip_cfg, &rmt_cfg, &strip));

    /* --- 创建三个任务 ---
     *
     * xTaskCreate(入口函数, 任务名, 栈大小(字节), 传给入口的参数,
     *             优先级(数字越大越高), 任务句柄(不需要就 NULL));
     *
     * 栈大小经验值: 只做简单计算的 2048 够用; 调用了 printf/浮点/
     * 复杂库的给 4096。栈溢出会在串口打印 "***ERROR*** A stack overflow"。
     *
     * 优先级安排: 按键(5) > 灯(4) > 温度(3)。
     * 按键最高, 因为它最"实时"; 温度最低, 晚几百毫秒无所谓。
     * 注意三个任务都有 vTaskDelay, 不会出现高优先级任务饿死低优先级的情况。
     */
    xTaskCreate(led_task,    "led",    4096, strip, 4, NULL);
    xTaskCreate(button_task, "button", 2048, NULL,  5, NULL);
    xTaskCreate(temp_task,   "temp",   4096, NULL,  3, NULL);
}

















///////////////////////////////
///////////////////////////////



// #include <math.h>      /* cosf() 计算呼吸曲线 */
// #include <stdint.h>    /* uint8_t 等定长整数类型 */

// #include "freertos/FreeRTOS.h"           /* FreeRTOS 基础类型/宏 */
// #include "freertos/task.h"               /* xTaskCreate, vTaskDelay, pdMS_TO_TICKS */
// #include "driver/gpio.h"                 /* GPIO 配置与电平读取 */
// #include "driver/temperature_sensor.h"   /* 片内温度传感器驱动 */
// #include "esp_err.h"                     /* ESP_OK / ESP_ERROR_CHECK */
// #include "esp_log.h"                     /* ESP_LOGI 等日志宏 */
// #include "esp_timer.h"                   /* esp_timer_get_time() 微秒级计时 */
// #include "led_strip.h"                   /* led_strip 组件 (WS2812 驱动) */




// void app_main(void)
// {
//     while (1)
//     {
//         ESP_LOGI("main","HelloWorld\r\n");
//         ESP_LOGE("main","HelloWorld\r\n");
//         printf("Hello World!\r\n");
//         vTaskDelay(10);
//     }

// }