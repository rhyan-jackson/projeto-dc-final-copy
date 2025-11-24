idf_component_register(
    SRCS "webservice.c"
    INCLUDE_DIRS "." "../../include"
    PRIV_REQUIRES
        esp_http_server  # Biblioteca do ESP-IDF
        sdcard        # O seu componente de SD (necessário para os headers)
        esp_timer
)