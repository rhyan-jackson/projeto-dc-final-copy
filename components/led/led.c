#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led_strip.h"

static const char *TAG = "LED";

#define LED_GPIO CONFIG_BLINK_GPIO

static led_strip_handle_t led_strip;

static TaskHandle_t blink_task_handle = NULL;
static const char *current_color = "off";

void led_blink_task(void *arg) {
    while (strcmp(current_color, "yellow") == 0) {
        led_strip_set_pixel(led_strip, 0, 16, 16, 0); // amarelo ligado
        led_strip_refresh(led_strip);
        vTaskDelay(pdMS_TO_TICKS(500));

        led_strip_set_pixel(led_strip, 0, 0, 0, 0); // LED apagado
        led_strip_refresh(led_strip);
        vTaskDelay(pdMS_TO_TICKS(500));
    }
    blink_task_handle = NULL;
    vTaskDelete(blink_task_handle);
}

esp_err_t configure_led(void)
{
    ESP_LOGI(TAG, "Configurando LED addressable...");

    led_strip_config_t strip_config = {
        .strip_gpio_num = LED_GPIO,
        .max_leds = 1,
    };

    // Configuração usando RMT (típica para WS2812)
    led_strip_rmt_config_t rmt_config = {
        .resolution_hz = 10 * 1000 * 1000, // 10 MHz
        .flags.with_dma = false,
    };

    esp_err_t ret = led_strip_new_rmt_device(&strip_config, &rmt_config, &led_strip);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao inicializar o LED strip: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = led_strip_clear(led_strip);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao limpar o LED: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "LED configurado com sucesso.");
    return ESP_OK;
}

void change_led(const char* color)
{
    current_color = color;

    // Se houver uma task de piscar, terminá-la
    if (blink_task_handle != NULL) {
        vTaskDelete(blink_task_handle);
        blink_task_handle = NULL;
    }
    
    if (strcmp(color, "yellow") == 0) {
        xTaskCreate(led_blink_task, "led_blink_task", 2048, NULL, 5, &blink_task_handle);
    } else if (strcmp(color, "red") == 0) {
        led_strip_set_pixel(led_strip, 0, 16, 0, 0);
        led_strip_refresh(led_strip);
    } else if (strcmp(color, "green") == 0) {
        led_strip_set_pixel(led_strip, 0, 0, 16, 0);
        led_strip_refresh(led_strip);
    } else {
        led_strip_set_pixel(led_strip, 0, 0, 0, 0);
        led_strip_refresh(led_strip);
    }
}