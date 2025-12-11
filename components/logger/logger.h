#pragma once
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Starts the background logging task.
 * * This task is responsible for:
 * 1. Periodically waking up.
 * 2. Signing data (HMAC).
 * 3. Saving to SD card (via SDService).
 * 4. Publishing to MQTT.
 * * @return esp_err_t ESP_OK on success.
 */
esp_err_t init_sensor_logger(void);

/**
 * @brief Stops and deletes the logger task.
 */
void term_sensor_logger(void);

/**
 * @brief Notifies the logger task to wake up immediately.
 * Used when a new sensor reading is available.
 */
void sensor_logger_notify_event(void);

#ifdef __cplusplus
}
#endif