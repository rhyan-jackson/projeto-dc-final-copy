#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "dht20.h"
#include "led.h"

// TODO: Criar uma Task para o sensor e fazer ele rodar somente nessa TASK e implementar outra TASK que lê as informações que o DHT leu de uma estrutura.

static const char *TAG = "MAIN";

void app_main(void)
{
    ESP_ERROR_CHECK(dht20_init_auto());
    ESP_ERROR_CHECK(init_led());

    while (1) {
        float temp, hum;

        if (dht20_read_auto(&temp, &hum) == ESP_OK) {
            ESP_LOGI(TAG, "Temperatura: %.2f °C, Humidade: %.2f %%", temp, hum);
        } else {
            ESP_LOGW(TAG, "Falha ao ler o DHT20");
        }

        set_led(16, 0, 0);    // Liga vermelho
        vTaskDelay(pdMS_TO_TICKS(10000));
    
        set_led(0, 16, 0);    // Liga verde
        vTaskDelay(pdMS_TO_TICKS(10000));
    
        blink_led(16, 16, 0, 100); // Liga amarelo
        vTaskDelay(pdMS_TO_TICKS(10000));
    }
}