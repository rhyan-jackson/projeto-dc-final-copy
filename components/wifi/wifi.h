#ifndef WIFI_H
#define WIFI_H

#include "esp_err.h"

/**
 * @brief Tenta conectar a uma rede Wi-Fi existente (Modo Station).
 * Esta função é BLOQUEANTE: o código espera aqui até conectar ou falhar.
 * * @param ssid Nome da rede (ex: "MinhaCasa")
 * @param pass Senha da rede
 * @return ESP_OK se conectou, ESP_FAIL se esgotou as tentativas.
 */
esp_err_t wifi_init_sta(const char* ssid, const char* pass);

/**
 * @brief Inicia o Wi-Fi no modo SoftAP (Access Point) de emergência.
 * Usa as configurações fixas do menuconfig (Kconfig).
 */
void wifi_init_softap(void);

#endif  // WIFI_H