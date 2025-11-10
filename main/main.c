#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

#include "dht20.h"
#include "sdcard.h"

static const char *TAG = "MAIN";

void app_main(void)
{

    // * Initialization area

    // DHT20 Initialization
    ESP_ERROR_CHECK(dht20_init_auto());

    // Initialize and mount SD card
    esp_err_t ret = sdcard_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to init SD card");
        return;
    }

    // Example: write some log lines
    sdcard_write_line("/sdcard/log.txt", "System boot");
    sdcard_write_line("/sdcard/log.txt", "Another log line");

    // Example: read a small config file
    char config_buf[256];
    if (sdcard_read_file("/sdcard/config.txt", config_buf, sizeof(config_buf)) == ESP_OK) {
        ESP_LOGI(TAG, "Config content:\n%s", config_buf);
    } else {
        ESP_LOGW(TAG, "Config file not found or failed to read");
    }

    // In a real application, sdcard_deinit() would usually be called
    // only when shutting down or when SD is no longer needed.
    // Here we keep it mounted for the entire lifetime.
    sdcard_deinit();

    while (1) {
        float temp, hum;
        if (dht20_read_auto(&temp, &hum) == ESP_OK) {
            ESP_LOGI(TAG, "Temperatura: %.2f °C, Humidade: %.2f %%", temp, hum);
        } else {
            ESP_LOGW(TAG, "Falha ao ler o DHT20");
        }
        vTaskDelay(pdMS_TO_TICKS(2000));
    }

}