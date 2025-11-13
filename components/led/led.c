#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "led_strip.h"

static const char *TAG = "LED";

#define LED_GPIO CONFIG_BLINK_GPIO

static led_strip_handle_t led_strip;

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
    if (!led_strip) {
        ESP_LOGW(TAG, "LED não inicializado!");
        return;
    }

    if (strcmp(color, "red") == 0) {
        led_strip_set_pixel(led_strip, 0, 16, 0, 0); // vermelho
    } else if (strcmp(color, "green") == 0) {
        led_strip_set_pixel(led_strip, 0, 0, 16, 0); // verde
    } else if (strcmp(color, "yellow") == 0) {
        led_strip_set_pixel(led_strip, 0, 16, 16, 0); // amarelo
    } else {
        led_strip_set_pixel(led_strip, 0, 0, 0, 0); // apagar
    }

    led_strip_refresh(led_strip);
}