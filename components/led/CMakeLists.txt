# components/dht20/CMakeLists.txt

idf_component_register(
    SRCS "led.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES led_strip
)