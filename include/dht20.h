#ifndef DHT20_H
#define DHT20_H

#include "esp_err.h"
#include "driver/i2c_master.h"

/* ---- DHT20 specifics ---- */
#define DHT20_ADDR 0x38  // Endereço I2C fixo do sensor DHT20

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Inicializa o DHT20 e o bus I2C.
 * 
 * @param bus_handle Ponteiro para o handle do bus I2C a criar.
 * @param dev_handle Ponteiro para o handle do dispositivo I2C a criar.
 * @return esp_err_t ESP_OK se bem-sucedido, ou erro do ESP-IDF.
 */
esp_err_t dht20_init(i2c_master_bus_handle_t *bus_handle, i2c_master_dev_handle_t *dev_handle);

/**
 * @brief Lê a temperatura e humidade do DHT20.
 * 
 * @param dev_handle Handle do dispositivo I2C.
 * @param temperature Ponteiro para armazenar a temperatura em °C.
 * @param humidity Ponteiro para armazenar a humidade em %.
 * @return esp_err_t ESP_OK se bem-sucedido, ou erro do ESP-IDF.
 */
esp_err_t dht20_read(i2c_master_dev_handle_t dev_handle, float *temperature, float *humidity);

#ifdef __cplusplus
}
#endif

#endif // DHT20_H