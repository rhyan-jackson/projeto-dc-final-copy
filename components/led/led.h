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
esp_err_t configure_led(void);

/**
 * @brief Define a cor do LED.
 *
 * @param color Nome da cor: "red", "green", "blue", "yellow", "off".
 *
 * @return ESP_OK se aplicado com sucesso, outro código de erro caso contrário.
 */
esp_err_t change_led(const char* color);

#ifdef __cplusplus
}
#endif