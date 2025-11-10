idf_component_register(SRCS "main.c" 
                            "dht20.c" 
                       PRIV_REQUIRES spi_flash esp_driver_i2c 
                       INCLUDE_DIRS "../include")