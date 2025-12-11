#include "uart.h"

#include "driver/uart.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_vfs_dev.h"

#define CONSOLE_UART_NUM UART_NUM_0
#define CONSOLE_UART_BAUD 115200
#define CONSOLE_UART_TX_GPIO 1
#define CONSOLE_UART_RX_GPIO 3

static const char* TAG = "UART_MGR";

esp_err_t uart_console_init(void) {
    // 1. Basic Configuration
    uart_config_t uart_config = {
        .baud_rate = CONSOLE_UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,

        // CRITICAL FIX: Use XTAL instead of Default (APB).
        // XTAL remains stable during Light Sleep, ensuring log output works
        // even when the CPU frequency scales down.
        .source_clk = UART_SCLK_XTAL,
    };

    // Attempt configuration. Fallback to default if XTAL fails.
    if (uart_param_config(CONSOLE_UART_NUM, &uart_config) != ESP_OK) {
        ESP_LOGW(TAG, "XTAL source failed. Falling back to DEFAULT clock.");
        uart_config.source_clk = UART_SCLK_DEFAULT;
        uart_param_config(CONSOLE_UART_NUM, &uart_config);
    }

    // 2. Pin Assignment
    ESP_ERROR_CHECK(uart_set_pin(CONSOLE_UART_NUM,
                                 CONSOLE_UART_TX_GPIO,
                                 CONSOLE_UART_RX_GPIO,
                                 UART_PIN_NO_CHANGE,
                                 UART_PIN_NO_CHANGE));

    // 3. Driver Installation
    // We need an RX buffer to handle incoming keystrokes
    ESP_ERROR_CHECK(uart_driver_install(CONSOLE_UART_NUM, 256, 0, 0, NULL, 0));

    // 4. VFS Connection
    // Links stdout/stdin/stderr to this UART driver
    esp_vfs_dev_uart_use_driver(CONSOLE_UART_NUM);

    // 5. Wakeup Configuration
    // Allows the ESP32 to wake from Light Sleep when the user types in the
    // console. Threshold is set to 3 edges.
    uart_set_wakeup_threshold(CONSOLE_UART_NUM, 3);
    uart_enable_rx_intr(CONSOLE_UART_NUM);

    ESP_LOGI(TAG, "Console UART initialized (XTAL Clock Source).");
    return ESP_OK;
}