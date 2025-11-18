#pragma once
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Inicializa o LED (GPIO ou addressable LED).
 *
 * Configura o periférico e apaga o LED no arranque.
 *
 * @return ESP_OK se a inicialização for bem-sucedida, outro código de erro caso contrário.
 */
esp_err_t init_led(void);

/**
 * @brief Define a cor do LED.
 *
 * @param color Nome da cor: "red", "green", "blue", "yellow", "off".
 *
 * @return ESP_OK se aplicado com sucesso, outro código de erro caso contrário.
 */

void set_led(uint8_t r, uint8_t g, uint8_t b);

void blink_led(uint8_t r, uint8_t g, uint8_t b, uint16_t period_ms);

#ifdef __cplusplus
}
#endif