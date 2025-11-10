idf_component_register(
    SRCS "led_test.c"
         "led.c"
    INCLUDE_DIRS "../include"
    PRIV_REQUIRES led_strip
)