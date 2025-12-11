#pragma once
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initializes the DHT20 sensor subsystem.
 *
 * Configures the I2C bus driver, adds the device, and launches the
 * background FreeRTOS task responsible for periodic polling.
 *
 * @return esp_err_t ESP_OK on success.
 */
esp_err_t dht20_init(void);

/**
 * @brief Performs a one-shot read of the sensor.
 *
 * Triggers a measurement, waits for completion, reads the data,
 * validates the CRC, and converts raw bytes to physical units.
 *
 * @param[out] temperature_c Pointer to store temperature (Celsius).
 * @param[out] humidity_percent Pointer to store humidity (%).
 * @return esp_err_t ESP_OK on success, ESP_ERR_INVALID_CRC or I2C errors
 * otherwise.
 */
esp_err_t dht20_read(float* temperature_c, float* humidity_percent);

#ifdef __cplusplus
}
#endif