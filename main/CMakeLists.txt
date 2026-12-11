# 应用层: 只依赖各外设 component, 自己不含驱动代码
idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "."
    REQUIRES led button temp_sensor wifi_sta ntp_time imu
)
