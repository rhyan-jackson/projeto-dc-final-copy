# main/CMakeLists.txt

idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "." "../include"
    REQUIRES dht20 sdcard cjson led tft wifi webservice nvs_flash
)
