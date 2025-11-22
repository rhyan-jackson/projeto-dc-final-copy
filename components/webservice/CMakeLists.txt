idf_component_register(
    SRCS "webservice.c" "web_server.c"
    INCLUDE_DIRS "." "include"
    REQUIRES
        esp_http_server  # Biblioteca do ESP-IDF
        sdservice        # O seu componente de SD (necessário para os headers)
        esp_log          # Para logs
)