# components/mqtt_app/CMakeLists.txt

idf_component_register(
    SRCS "mqtt_app.c" "mqtt_service.c"
    INCLUDE_DIRS "." "../../include"
    PRIV_REQUIRES mqtt esp_partition nvs_flash esp_netif app_update led
    EMBED_TXTFILES "certs/server_cert.pem"
)