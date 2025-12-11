# main/CMakeLists.txt

idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "." "../include"
    REQUIRES dht20 sdcard cjson led tft wifi webservice mqtt_app logger nvs_flash esp_netif cryptoservice sys_uart
)
