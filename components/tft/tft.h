#pragma once
#include "esp_err.h"
#include "st7735.h" // Inclui para ter acesso às cores (ST7735_WHITE, etc.)
#include <stdint.h>

// --- Definições de Cores (Facilitadores) ---
#define TFT_BLACK   ST7735_BLACK
#define TFT_WHITE   ST7735_WHITE
#define TFT_RED     ST7735_RED
#define TFT_GREEN   ST7735_GREEN
#define TFT_BLUE    ST7735_BLUE
#define TFT_YELLOW  ST7735_YELLOW

// --- Inicialização ---
// Inicializa o Display (SPI) e o Backlight (PWM/ADC)
esp_err_t tft_init(void);

// --- Funções de Desenho e Texto ---

// Limpa a tela com uma cor específica
void tft_fill_screen(uint16_t color);

// Desenha um retângulo preenchido (NECESSÁRIO PARA O GRÁFICO)
void tft_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);

// Escreve uma string na tela
// x, y: Posição inicial
// text: O texto a escrever
// color: Cor do texto
// bg: Cor do fundo (background)
// size: Tamanho (1 = pequeno, 2 = médio, etc.)
void tft_write(uint16_t x, uint16_t y, const char *text, uint16_t color, uint16_t bg, uint8_t size);

// Desenha um pixel (útil para gráficos simples)
void tft_pixel(uint16_t x, uint16_t y, uint16_t color);

// --- Controle do Backlight (Mantido mas encapsulado no init) ---
esp_err_t tft_backlight_init(void);
void tft_backlight_task(void *pvParameters);