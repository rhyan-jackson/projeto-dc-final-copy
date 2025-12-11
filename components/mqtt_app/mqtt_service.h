#ifndef _MQTT_SERVICE_H_
#define _MQTT_SERVICE_H_

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define MQTT_MAX_PAYLOAD_LEN 128
#define MQTT_SENSOR_TOPIC "/topic/sensor_data"

/**
 * @brief Structure representing a single MQTT message payload.
 */
typedef struct {
    char payload[MQTT_MAX_PAYLOAD_LEN];
} mqtt_request_t;

/**
 * @brief Initializes the MQTT Service.
 *
 * Creates the internal queue and the background task responsible for
 * publishing messages asynchronously.
 *
 * @param[in] client Void pointer to the esp_mqtt_client_handle_t.
 * @return esp_err_t ESP_OK on success, or ESP_ERR_NO_MEM on failure.
 */
esp_err_t mqtt_service_init(void* client);

/**
 * @brief Enqueues sensor data for asynchronous publishing.
 *
 * Formats the data into a JSON string and adds it to the transmission queue.
 * This function is non-blocking.
 *
 * @param[in] temperature Temperature value in Celsius.
 * @param[in] humidity    Humidity value in Percent.
 * @return esp_err_t ESP_OK if queued, ESP_ERR_TIMEOUT if queue is full.
 */
esp_err_t mqtt_log_sensor_data_async(float temperature, float humidity);

/**
 * @brief Signals the service that the MQTT connection is active.
 * The service will begin processing the queue.
 */
void mqtt_service_set_connected(void);

/**
 * @brief Signals the service that the MQTT connection is lost.
 * The service will pause processing and buffer messages.
 */
void mqtt_service_set_disconnected(void);

#endif /* _MQTT_SERVICE_H_ */