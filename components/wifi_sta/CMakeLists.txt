# WiFi Station: 协议栈 + 事件循环 + 网络接口 + NVS
idf_component_register(
    SRCS "wifi_sta.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_wifi esp_event esp_netif nvs_flash
)
