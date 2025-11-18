#ifndef REST_SERVER_H
#define REST_SERVER_H

#include "esp_err.h"

/**
 * @brief Inicia o servidor HTTP (REST) na porta padrão (80).
 *
 * Requisitos:
 *  - A pilha de rede já deve estar inicializada.
 *  - No teu caso, basta chamares isto DEPOIS do wifi_manager_init()
 *    e wifi_manager_start_ap().
 *
 * Retorna:
 *  - ESP_OK em sucesso
 *  - Outro código de erro em falha
 */
esp_err_t rest_server_start(void);

/**
 * @brief Para o servidor HTTP, se estiver a correr.
 */
void rest_server_stop(void);

#endif // REST_SERVER_H
