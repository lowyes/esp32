# 片内温度传感器
idf_component_register(
    SRCS "temp_sensor.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_driver_tsens
)
