#ifndef WEB_SERVICE_H
#define WEB_SERVICE_H

#include "esp_err.h"
#include "esp_http_server.h"

/**
 * @brief Inicia o servidor web.
 * @note Assume que o sdservice_init() já foi chamado e o Wi-Fi está conectado/ativo.
 */
httpd_handle_t start_webserver(void);

/**
 * @brief Para o servidor web.
 */
void stop_webserver(httpd_handle_t server);

#endif