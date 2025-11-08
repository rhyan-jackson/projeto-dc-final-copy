idf_component_register(SRCS "hello_world_main.c" "dht20_test.c"
                       PRIV_REQUIRES spi_flash
                       INCLUDE_DIRS "include")
