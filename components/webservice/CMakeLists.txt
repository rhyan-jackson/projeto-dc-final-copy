# components/webservice/CMakeLists.txt

idf_component_register(
    SRCS "webservice.c"
    INCLUDE_DIRS "." "../../include"
    REQUIRES
        esp_http_server  # Biblioteca do ESP-IDF
        sdcard        # O seu componente de SD (necessário para os headers)
        esp_timer
)