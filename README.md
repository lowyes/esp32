# ESP32-S3 RGB 呼吸灯 + 温度打印

基于 ESP-IDF 的小工程：

- 板载 WS2812 RGB 灯做呼吸效果（亮度正弦变化）
- 按下 **BOOT** 键在 红/绿/蓝/黄/青/紫 之间切换颜色
- 串口每秒打印一次芯片内部温度

## 工程结构

```
components/                每个外设一个独立组件（可复制到别的项目复用）
├── led/                   WS2812 呼吸灯：RMT 驱动 + NVS 颜色持久化
├── button/                BOOT 键轮询 + 去抖，按下时回调
├── temp_sensor/           片内温度周期采样
├── wifi_sta/              WiFi Station 连接
│   └── Kconfig.projbuild  WiFi SSID / 密码配置项
└── ntp_time/              SNTP 网络对时

main/                      应用层，只负责把组件接起来
├── main.c
└── Kconfig.projbuild      引脚配置项

sdkconfig.defaults         芯片/Flash/PSRAM 默认配置
```

依赖方向只能单向：`main → components → ESP-IDF`。
组件之间不互相引用，需要联动时用回调（见 `button_start(..., on_press)`）。

新增一个外设的步骤：

```bash
mkdir -p components/xxx/include
# 写 xxx.c / include/xxx.h / CMakeLists.txt
# 在 main/CMakeLists.txt 的 REQUIRES 里加上 xxx
```

## 硬件假设

| 项目 | 默认值 | 说明 |
| --- | --- | --- |
| 芯片 | ESP32-S3 N16R8 | 16MB Flash + 8MB Octal PSRAM |
| RGB 灯 | WS2812，GPIO48 | 在 `menuconfig` 中可改 |
| BOOT 键 | GPIO0，低电平有效 | 在 `menuconfig` 中可改 |

如果你的板子 RGB 灯不在 GPIO48（如 DevKitC-1 v1.1 是 GPIO38），
运行 `idf.py menuconfig` → `Project configuration` 里修改即可。

## 编译与烧录

```bash
# 1. 激活 ESP-IDF 环境（每个新终端都要执行）
source ~/esp/esp-idf/export.sh

# 2. 设置目标芯片
idf.py set-target esp32s3

# 3. (可选) 修改引脚配置
idf.py menuconfig

# 4. 编译
idf.py build

# 5. 烧录并打开串口监视器（把 /dev/ttyUSB0 换成你的串口）
idf.py -p /dev/ttyUSB0 flash monitor
```

串口监视器里 `Ctrl+]` 退出。

## 预期串口输出

```
I (312) rgb-breath: ESP32-S3 RGB 呼吸灯启动 (RGB=GPIO48, BOOT=GPIO0)
I (322) rgb-breath: 芯片温度: 42.5 °C
I (1322) rgb-breath: 芯片温度: 42.1 °C
I (2322) rgb-breath: 切换颜色: 绿
```

> 提示：内部温度传感器测的是芯片裸片温度，空闲时通常 40~50°C，
> 比环境温度高不少，属于正常现象。

## 许可证

本项目代码采用 [MIT License](LICENSE)。

第三方依赖：

| 组件 | 版本 | 许可证 |
| --- | --- | --- |
| [espressif/led_strip](https://components.espressif.com/components/espressif/led_strip) | 3.1.1 | Apache-2.0 |
| ESP-IDF | 5.5.6 | Apache-2.0 |

