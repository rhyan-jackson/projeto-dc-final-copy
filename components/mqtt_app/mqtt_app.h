#pragma once
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Configures and starts the MQTT application layer.
 *
 * This function initializes the ESP-MQTT client with the certificates
 * embedded in the firmware, sets up the MQTT Service (Queue), registers
 * the event handlers, and connects to the broker defined in
 * `CONFIG_BROKER_URI`.
 *
 * @return esp_err_t ESP_OK on success, or specific error code.
 */
esp_err_t mqtt_app_start(void);

#ifdef __cplusplus
}
#endif