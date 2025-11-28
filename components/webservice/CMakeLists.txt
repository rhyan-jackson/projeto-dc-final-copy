# components/webservice/CMakeLists.txt

idf_component_register(
    SRCS "webservice.c"
    INCLUDE_DIRS "." "../../include"
    REQUIRES
        esp_https_server
        sdcard
        esp_timer
    EMBED_TXTFILES "certs/cacert.pem" "certs/prvtkey.pem"
)