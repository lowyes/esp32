# SNTP 对时: 时间相关 API 在 lwip 组件里
idf_component_register(
    SRCS "ntp_time.c"
    INCLUDE_DIRS "include"
    REQUIRES lwip
)
