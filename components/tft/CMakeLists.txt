# components/tft/CMakeLists.txt

idf_component_register(
    SRCS "tft.c" "graph.c"
    INCLUDE_DIRS "." "../../include/"
    REQUIRES driver esp_adc led st7735_driver
)
