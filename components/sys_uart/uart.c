#include "uart.h"

#include "driver/uart.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_vfs_dev.h"

// Usamos UART0 que é o padrão do ESP32 para log/flash
#define CONSOLE_UART_NUM UART_NUM_0
#define CONSOLE_UART_BAUD 115200
#define CONSOLE_UART_TX_GPIO 1  // Padrão ESP32-C6
#define CONSOLE_UART_RX_GPIO 3  // Padrão ESP32-C6

static const char* TAG = "UART_MGR";

esp_err_t uart_console_init(void) {
    // 1. Configuração Básica
    uart_config_t uart_config = {
        .baud_rate = CONSOLE_UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,

        // [CORREÇÃO ESP32-C6]
        // Usar XTAL em vez de REF_TICK. O Cristal é estável no Light Sleep.
        .source_clk = UART_SCLK_XTAL,
    };

    // Tenta instalar. Se falhar, usa o DEFAULT.
    if (uart_param_config(CONSOLE_UART_NUM, &uart_config) != ESP_OK) {
        ESP_LOGW(TAG, "Clock XTAL falhou. Usando DEFAULT.");
        uart_config.source_clk = UART_SCLK_DEFAULT;
        uart_param_config(CONSOLE_UART_NUM, &uart_config);
    }

    // 2. Definir Pinos
    ESP_ERROR_CHECK(uart_set_pin(CONSOLE_UART_NUM,
                                 CONSOLE_UART_TX_GPIO,
                                 CONSOLE_UART_RX_GPIO,
                                 UART_PIN_NO_CHANGE,
                                 UART_PIN_NO_CHANGE));

    // 3. Instalar Driver (Buffer RX necessário)
    ESP_ERROR_CHECK(uart_driver_install(CONSOLE_UART_NUM, 256, 0, 0, NULL, 0));

    // 4. Conectar VFS (Para o printf funcionar com este driver)
    esp_vfs_dev_uart_use_driver(CONSOLE_UART_NUM);

    // 5. Configurar Wakeup (Acordar ao digitar)
    // No C6, o threshold deve ser ajustado com cuidado.
    // Tentamos ativar, mas se falhar não é crítico.
    uart_set_wakeup_threshold(CONSOLE_UART_NUM, 3);
    uart_enable_rx_intr(CONSOLE_UART_NUM);

    ESP_LOGI(TAG, "Console UART configurada para Light Sleep (Fonte: XTAL).");
    return ESP_OK;
}