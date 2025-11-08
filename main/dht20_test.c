#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "dht20.h"

static const char *TAG = "MAIN";

void app_main(void)
{
    i2c_master_bus_handle_t bus_handle;
    i2c_master_dev_handle_t dev_handle;
    float temp, hum;

    ESP_ERROR_CHECK(dht20_init(&bus_handle, &dev_handle));

    while (1) {
        if (dht20_read(dev_handle, &temp, &hum) == ESP_OK) {
            ESP_LOGI(TAG, "Temperatura: %.2f °C, Humidade: %.2f %%", temp, hum);
        } else {
            ESP_LOGW(TAG, "Falha ao ler o DHT20");
        }
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}