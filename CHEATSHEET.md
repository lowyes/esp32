# ESP32 / ESP-IDF 速查表

> 目标不是背 API，而是记住**模式**。查得到的东西不用记。

---

## 一、只有 5 个必须条件反射的骨架

### 1. 创建任务

```c
void my_task(void *arg) {
    while (1) {
        // 干活
        vTaskDelay(pdMS_TO_TICKS(100));   // 单位是 tick，用这个宏换算毫秒
    }
}
xTaskCreate(my_task, "my", 4096, NULL, 5, NULL);
//           入口     名字  栈    参数 优先级 句柄
```

栈大小经验值：纯计算 2048；有 printf/浮点/复杂库 4096~8192。
优先级：越大越高（0~24），别把任务写成死循环不延时，会饿死低优先级。

完整函数声明（FreeRTOS 原版，带逐参数注释）：

```c
BaseType_t xTaskCreate(
    TaskFunction_t             pxTaskCode,      // 入口函数: void (*)(void *)
    const char * const         pcName,          // 任务名, 仅调试用, 最多 configMAX_TASK_NAME_LEN-1 字符
    const configSTACK_DEPTH_TYPE usStackDepth,  // 栈深度: ESP-IDF 下单位是「字节」(原生 FreeRTOS 是「字」)
    void * const               pvParameters,    // 传给入口函数的参数, 只能一个指针, 不需要就 NULL
    UBaseType_t                uxPriority,      // 优先级: 0 最低, configMAX_PRIORITIES-1 最高(默认 24)
    TaskHandle_t * const       pxCreatedTask    // 输出任务句柄, 用于 delete/notify, 不需要就 NULL
);
```

返回值：

```c
pdPASS    创建成功
errCOULD_NOT_ALLOCATE_REQUIRED_MEMORY  堆内存不够(栈分配失败)
```

对应到本项目的调用：

```c
xTaskCreate(button_task, "button", 2048, NULL, 5, NULL);
//          ↑入口        ↑名字     ↑栈  ↑参数 ↑优先级 ↑不要句柄
```

| 参数 | 本项目取值 | 说明 |
| --- | --- | --- |
| `pxTaskCode` | `button_task` | 必须是 `void f(void *arg)` 形状 |
| `pcName` | `"button"` | 崩溃日志、`vTaskList` 里显示这个名字 |
| `usStackDepth` | 2048 | 按键任务只用 GPIO，够用 |
| `pvParameters` | `NULL` | 按键任务靠文件级静态变量拿参数 |
| `uxPriority` | 5 | 比灯(4)、温度(3)高，保证按键不丢 |
| `pxCreatedTask` | `NULL` | 不打算中途删除/通知它 |

`PRIVILEGED_FUNCTION` 是宏，表示该函数只能被内核或特权代码调用，用户代码不用管。

常见错误：

- 忘记检查返回值 → 内存不足时静默失败，任务根本没跑
- 栈给小了 → `***ERROR*** A stack overflow in task xxx`
- 入口函数签名写错（比如返回 int）→ 编译警告，运行时崩

### 2. 错误处理

```c
ESP_ERROR_CHECK(func());      // 失败就打印文件名+行号并 abort
```

函数返回 `esp_err_t` 时用它；不需要"优雅恢复"的初始化代码一律这么写。
循环里频繁调用的（如读传感器）不要用，改成判断 + 日志 + 重试。

### 3. 日志

```c
static const char *TAG = "my";
ESP_LOGE(TAG, "错误 %d", code);   // 红
ESP_LOGW(TAG, "警告");
ESP_LOGI(TAG, "信息");
ESP_LOGD(TAG, "调试");            // 默认不输出
```

`menuconfig → Log output` 可以按级别/按 TAG 过滤，release 时能整段编译掉。

### 4. 外设初始化三件套

```c
xxx_config_t cfg = { ... };       // ① 填配置（结构体，未填的字段为 0）
xxx_init(&cfg);                   // ② 初始化
xxx_start();                      // ③ 启动（有的外设不需要）
```

例：`led_strip_config_t` → `led_strip_new_rmt_device` → 直接用
例：`wifi_init_config_t` → `esp_wifi_init` → `esp_wifi_start`

### 5. 事件回调

```c
static void handler(void *arg, esp_event_base_t base, int32_t id, void *data) {
    if (base == XXX_EVENT && id == XXX_EVENT_YYY) { /* 只做标记 */ }
}
esp_event_handler_instance_register(XXX_EVENT, ESP_EVENT_ANY_ID, handler, NULL, &inst);
```

回调跑在系统事件任务里，**不能阻塞**、不能 `vTaskDelay`。耗时活交给队列/事件组通知别的任务。

---

## 二、命名规律（记住这个就够查了）

ESP-IDF 的函数名几乎都是 `对象_动作`：

| 前缀 | 例子 |
| --- | --- |
| `esp_wifi_` | `init` / `set_mode` / `set_config` / `start` / `connect` |
| `gpio_` | `config` / `set_level` / `get_level` / `set_direction` |
| `led_strip_` | `set_pixel` / `refresh` / `clear` / `del` |
| `nvs_` | `flash_init` / `open` / `set_str` / `get_str` / `commit` |
| `xTask` | `Create` / `Delete` / `Delay` / `Notify` |
| `esp_timer_` | `get_time` / `create` / `start` |

常见动词含义：

```
init / create      创建资源
config / set       设置参数
start / enable     启动
stop / disable     停止
get / read         读取
set / write        写入
register           注册回调
delete / del       释放
```

---

## 三、本项目已用过的 API

| 功能 | 函数 | 头文件 |
| --- | --- | --- |
| GPIO 配置 | `gpio_config(&io)` | `driver/gpio.h` |
| 读电平 | `gpio_get_level(pin)` | 同上 |
| 写电平 | `gpio_set_level(pin, 0/1)` | 同上 |
| 创建任务 | `xTaskCreate(...)` | `freertos/task.h` |
| 任务延时 | `vTaskDelay(pdMS_TO_TICKS(ms))` | 同上 |
| 日志 | `ESP_LOGI/W/E(tag, fmt, ...)` | `esp_log.h` |
| 错误检查 | `ESP_ERROR_CHECK(x)` | `esp_err.h` |
| 高精度计时 | `esp_timer_get_time()` 微秒 | `esp_timer.h` |
| WS2812 | `led_strip_new_rmt_device` / `set_pixel` / `refresh` | `led_strip.h` |
| 温度 | `temperature_sensor_install/enable/get_celsius` | `driver/temperature_sensor.h` |
| NVS | `nvs_flash_init` / `nvs_open` / `nvs_set_str` / `nvs_commit` | `nvs_flash.h` |
| WiFi | `esp_wifi_init/set_mode/set_config/start/connect` | `esp_wifi.h` |
| 事件循环 | `esp_event_loop_create_default` | `esp_event.h` |
| 事件组 | `xEventGroupCreate/SetBits/WaitBits` | `freertos/event_groups.h` |
| 网络接口 | `esp_netif_init` / `esp_netif_create_default_wifi_sta` | `esp_netif.h` |
| 网络对时 | `esp_sntp_init` / `esp_sntp_setservername` | `esp_sntp.h` |

---

## 四、查东西的三条路（都在本地，不用联网）

### 路线 1：Ctrl + 点击（最快）

VS Code 里按住 `Ctrl` 点函数名 → 跳到头文件原文。头文件的注释就是最权威的文档。
前提：项目编译过一次（生成了 `build/compile_commands.json`）。

### 路线 2：直接读头文件

```bash
ls ~/esp/esp-idf/components/esp_driver_gpio/include/driver/gpio.h
less ~/esp/esp-idf/components/esp_driver_i2c/include/driver/i2c_master.h
```

每个外设的头文件都在 `components/*/include/driver/` 下，函数声明上方的注释就是说明。

### 路线 3：抄官方例程

```bash
ls ~/esp/esp-idf/examples/peripherals/       # gpio i2c spi adc ledc rmt uart ...
ls ~/esp/esp-idf/examples/network/           # wifi http mqtt ...
ls ~/esp/esp-idf/examples/storage/           # nvs fatfs spiffs
```

每个目录都有 `main/*.c`，改个引脚就能编译跑。**这是最高效的学习方式**——
先跑通例程，再改成你想要的样子。

---

## 五、学习顺序（每个只做"最小 demo + 改一个参数"）

| 阶段 | 内容 | 例程位置 | 验证标准 |
| --- | --- | --- | --- |
| 1 | GPIO 输出（闪灯） | `examples/peripherals/gpio/generic_gpio` | 灯按你要的频率闪 |
| 2 | GPIO 输入 + 去抖 | 同上 | 按键切换状态不抖 |
| 3 | 定时器 / esp_timer | `examples/system/esp_timer` | 精确定时 1ms |
| 4 | UART 收发 | `examples/peripherals/uart` | 串口回显 |
| 5 | I2C 读传感器 | `examples/peripherals/i2c/i2c_tools` | 扫到设备地址 |
| 6 | ADC 读电压 | `examples/peripherals/adc` | 读数随电压变化 |
| 7 | PWM 调光（LEDC） | `examples/peripherals/ledc` | 呼吸灯不用 RMT |
| 8 | NVS 存数据 | `examples/storage/nvs_rw_value` | 重启后值还在 |
| 9 | WiFi 连接 | `examples/wifi/getting_started/station` | 拿到 IP |
| 10 | HTTP 请求 | `examples/protocols/http_client` | 打印网页内容 |
| 11 | OTA 升级 | `examples/system/ota` | 远程更新固件 |

---

## 六、记不住怎么办（真实做法）

1. **做一个自己的 cheatsheet**（就是这份），每用到一个新函数就加一行
2. **同一个函数用够 3 次**就自然记住了，用不到的不用记
3. **遇到报错先看第一条 `error:`**，后面的都是连带
4. **别抄大段代码**，先抄最小的能跑的版本，再往里加
5. 看不懂的 API：`Ctrl+点击` 看头文件注释，比搜索引擎快
