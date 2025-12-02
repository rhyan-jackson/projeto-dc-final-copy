#ifndef _MQTT_SERVICE_H_
#define _MQTT_SERVICE_H_

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define MQTT_MAX_PAYLOAD_LEN 128
#define MQTT_SENSOR_TOPIC "/topic/sensor_data"

typedef struct {
    char payload[MQTT_MAX_PAYLOAD_LEN];
} mqtt_request_t;

// Substituir esp_mqtt_client_handle_t por void*
esp_err_t mqtt_service_init(void *client);
esp_err_t mqtt_log_sensor_data_async(float temperature, float humidity);
void mqtt_service_set_connected(void);
void mqtt_service_set_disconnected(void);

#endif /* _MQTT_SERVICE_H_ */