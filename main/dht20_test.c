#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "dht20.h"

static const char *TAG = "MAIN";

void app_main(void)
{
    ESP_ERROR_CHECK(dht20_init_auto());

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