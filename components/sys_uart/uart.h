#ifndef SYS_UART_H
#define SYS_UART_H

#include "esp_err.h"

/**
 * @brief Inicializa a UART de consola segura para Light Sleep.
 * * Reconfigura a UART0 para usar a fonte de clock REF_TICK (ou XTAL),
 * permitindo que a CPU entre em Light Sleep (DFS) sem gerar lixo no terminal.
 * Também configura o Wakeup por interrupção na linha RX.
 * * @return esp_err_t ESP_OK em caso de sucesso.
 */
esp_err_t uart_console_init(void);

#endif  // SYS_UART_H