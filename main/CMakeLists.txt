# main/CMakeLists.txt

idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "." "../include"
<<<<<<< HEAD
    REQUIRES dht20 sdcard cjson led tft wifi webservice mqtt_app nvs_flash
=======
    REQUIRES dht20 sdcard cjson led tft wifi webservice logger nvs_flash
>>>>>>> master
)
