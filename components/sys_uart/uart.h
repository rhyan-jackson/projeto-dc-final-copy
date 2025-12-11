#ifndef SYS_UART_H
#define SYS_UART_H

#include "esp_err.h"

/**
 * @brief Initializes the Console UART for Safe Light Sleep.
 *
 * Reconfigures UART0 to use the XTAL clock source. This is critical
 * because the default APB clock stops during Light Sleep (DFS), which
 * would otherwise cause garbage characters on the terminal.
 *
 * It also enables Wakeup on RX, allowing the CPU to wake up when keys are
 * typed.
 *
 * @return esp_err_t ESP_OK on success.
 */
esp_err_t uart_console_init(void);

#endif  // SYS_UART_H