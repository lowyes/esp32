idf_component_register(
    SRCS "imu.c"
    INCLUDE_DIRS "include"
    REQUIRES i2c_bus bmi270_driver nvs_flash attitude
)
