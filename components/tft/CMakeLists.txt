# components/tft/CMakeLists.txt

idf_component_register(
    SRCS "tft.c"
    INCLUDE_DIRS "."
    REQUIRES driver esp_adc led
)
