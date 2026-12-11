# 裁剪自 espressif/bmi270 1.1.0 (Apache-2.0)
# 原组件还包含 bmi270_sensor_hub.c, 它依赖 espressif/sensor_hub,
# 而那个组件在 ESP-IDF 5.5 下编译失败(使用了已删除的 portTICK_RATE_MS)。
# 我们不用 sensor_hub 抽象层, 所以只保留核心驱动。
idf_component_register(
    SRCS "src/bmi270.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "include_priv"
    REQUIRES esp_driver_i2c esp_driver_spi
)
