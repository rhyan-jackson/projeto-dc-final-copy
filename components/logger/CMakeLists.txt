# components/logger/CMakeLists.txt

idf_component_register(
    SRCS "sensor_logger.c"
    INCLUDE_DIRS "." "../../include"
    PRIV_REQUIRES sdcard esp_timer mqtt_app led cryptoservice
)