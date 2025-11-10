#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "led_strip.h"

static const char *TAG = "LED";

#define LED_GPIO 8

led_strip_handle_t led_strip;

void change_led(const char* color) {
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

void configure_led(void)
{
    ESP_LOGI(TAG, "Configurando LED addressable...");

    led_strip_config_t strip_config = {
        .strip_gpio_num = LED_GPIO,
        .max_leds = 1,
    };

    // Configuração usando RMT (mais comum para WS2812)
    led_strip_rmt_config_t rmt_config = {
        .resolution_hz = 10 * 1000 * 1000, // 10MHz
        .flags.with_dma = false,
    };
    ESP_ERROR_CHECK(led_strip_new_rmt_device(&strip_config, &rmt_config, &led_strip));

    // Apagar LED no arranque
    led_strip_clear(led_strip);
}