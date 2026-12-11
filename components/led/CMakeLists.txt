# WS2812 灯带
#   esp_driver_rmt    RMT 外设发波形
#   esp_driver_gpio   led.h 暴露了 gpio_num_t
#   esp_timer         呼吸相位计时
#   nvs_flash         颜色持久化
#   espressif__led_strip  组件管理器下载的驱动
idf_component_register(
    SRCS "led.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_driver_rmt esp_driver_gpio esp_timer nvs_flash espressif__led_strip
)
