#pragma once
#include "esp_err.h"

// Inicializa o PWM e o ADC do backlight
esp_err_t tft_backlight_init(void);

// Task que ajusta brilho automaticamente (chama xTaskCreate no init)
void tft_backlight_task(void *pvParameters);