#include "led.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led_strip.h"

static const char* TAG = "LED";

#define LED_GPIO CONFIG_BLINK_GPIO

// Variável estática: Só este ficheiro a vê. Guarda o ID da tarefa "Ouvinte".
static TaskHandle_t xLedNotifyTaskHandle = NULL;
static TaskHandle_t xMainLedTaskHandle =
    NULL;  // NOVO: Handle da tarefa principal
static TaskHandle_t xRainbowTaskHandle =
    NULL;  // NOVO: Handle da tarefa Rainbow

static led_strip_handle_t led_strip;

typedef struct {
    uint8_t red;
    uint8_t green;
    uint8_t blue;
} rgb;

static volatile rgb current_color = {0, 0, 0};
static volatile bool blink_activate = 0;
static volatile bool blink_alternate = 1;
static volatile uint16_t period = 1000;

// --- TAREFA OUVINTE (A que fica à espera da notificação) ---
static void vTaskLedControl(void* pvParameters) {
    uint32_t comandoRecebido = 0;
    for (;;) {
        // Fica a dormir até receber notificação
        xTaskNotifyWait(0, 0, &comandoRecebido, portMAX_DELAY);

        // Processa o comando
        if (comandoRecebido == LED_STATE_ERROR) {
            set_led_static_color(16, 0, 0);  // Vermelho
        } else if (comandoRecebido == LED_STATE_NORMAL) {
            set_led_static_color(0, 16, 0);  // Verde
        } else if (comandoRecebido == LED_STATE_TRANSMISSION) {
            // Exemplo: Amarelo a piscar rápido durante transmissão
            set_led_blink_color(16, 16, 0, 500);
        }
    }
}

void led_task(void* arg) {
    while (1) {
        if (blink_activate) {
            if (blink_alternate) {
                led_strip_set_pixel(led_strip,
                                    0,
                                    current_color.red,
                                    current_color.green,
                                    current_color.blue);
            } else {
                led_strip_set_pixel(led_strip, 0, 0, 0, 0);
            }
            blink_alternate ^= 1;
        } else {
            led_strip_set_pixel(led_strip,
                                0,
                                current_color.red,
                                current_color.green,
                                current_color.blue);
        }
        led_strip_refresh(led_strip);
        vTaskDelay(pdMS_TO_TICKS(period));
    }
}

void led_rainbow(void* arg) {
    // AJUSTES:
    // Mude este valor para fazer o arco-íris rodar mais rápido ou devagar
    const int VELOCIDADE_MS = 50;
    // Mude este valor se quiser mais luz (cuidado com o consumo de energia)
    const int BRILHO_MAX = 16;

    // Começamos com Vermelho puro
    int r = BRILHO_MAX;
    int g = 0;
    int b = 0;

    while (1) {
        // -----------------------------------------------------
        // FASE 1: Vermelho -> Amarelo (O Verde sobe)
        // -----------------------------------------------------
        for (int i = 0; i < BRILHO_MAX; i++) {
            g++;
            led_strip_set_pixel(led_strip, 0, r, g, b);
            led_strip_refresh(led_strip);
            vTaskDelay(pdMS_TO_TICKS(VELOCIDADE_MS));
        }

        // -----------------------------------------------------
        // FASE 2: Amarelo -> Verde (O Vermelho desce)
        // -----------------------------------------------------
        for (int i = 0; i < BRILHO_MAX; i++) {
            r--;
            led_strip_set_pixel(led_strip, 0, r, g, b);
            led_strip_refresh(led_strip);
            vTaskDelay(pdMS_TO_TICKS(VELOCIDADE_MS));
        }

        // -----------------------------------------------------
        // FASE 3: Verde -> Ciano (O Azul sobe)
        // -----------------------------------------------------
        for (int i = 0; i < BRILHO_MAX; i++) {
            b++;
            led_strip_set_pixel(led_strip, 0, r, g, b);
            led_strip_refresh(led_strip);
            vTaskDelay(pdMS_TO_TICKS(VELOCIDADE_MS));
        }

        // -----------------------------------------------------
        // FASE 4: Ciano -> Azul (O Verde desce)
        // -----------------------------------------------------
        for (int i = 0; i < BRILHO_MAX; i++) {
            g--;
            led_strip_set_pixel(led_strip, 0, r, g, b);
            led_strip_refresh(led_strip);
            vTaskDelay(pdMS_TO_TICKS(VELOCIDADE_MS));
        }

        // -----------------------------------------------------
        // FASE 5: Azul -> Roxo/Magenta (O Vermelho sobe)
        // -----------------------------------------------------
        for (int i = 0; i < BRILHO_MAX; i++) {
            r++;
            led_strip_set_pixel(led_strip, 0, r, g, b);
            led_strip_refresh(led_strip);
            vTaskDelay(pdMS_TO_TICKS(VELOCIDADE_MS));
        }

        // -----------------------------------------------------
        // FASE 6: Roxo -> Vermelho (O Azul desce)
        // -----------------------------------------------------
        for (int i = 0; i < BRILHO_MAX; i++) {
            b--;
            led_strip_set_pixel(led_strip, 0, r, g, b);
            led_strip_refresh(led_strip);
            vTaskDelay(pdMS_TO_TICKS(VELOCIDADE_MS));
        }
    }
}

// --- FUNÇÃO PÚBLICA PARA ENVIAR NOTIFICAÇÃO ---
void led_report_state(uint32_t state) {
    // Verifica se a tarefa existe antes de tentar notificar
    if (xLedNotifyTaskHandle != NULL) {
        xTaskNotify(xLedNotifyTaskHandle, state, eSetValueWithOverwrite);
    }
}

esp_err_t init_led(void) {
    ESP_LOGI(TAG, "Configurando LED addressable...");

    led_strip_config_t strip_config = {
        .strip_gpio_num = LED_GPIO,
        .max_leds = 1,
    };

    // Configuração RMT (WS2812)
    led_strip_rmt_config_t rmt_config = {
        .resolution_hz = 10 * 1000 * 1000,  // 10 MHz
        .flags.with_dma = false,
    };

    esp_err_t ret =
        led_strip_new_rmt_device(&strip_config, &rmt_config, &led_strip);
    if (ret != ESP_OK) {
        ESP_LOGE(
            TAG, "Falha ao inicializar o LED strip: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = led_strip_clear(led_strip);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao limpar o LED: %s", esp_err_to_name(ret));
        return ret;
    }

    // --- CORREÇÃO AQUI ---
    // Passamos o endereço de &xMainLedTaskHandle em vez de NULL.
    // Isto permite que o led_rainbow_start consiga suspender esta tarefa
    // depois.
    xTaskCreate(led_task, "led_task", 2048, NULL, 5, &xMainLedTaskHandle);

    xTaskCreate(
        vTaskLedControl, "led_ctrl", 2048, NULL, 5, &xLedNotifyTaskHandle);

    ESP_LOGI(TAG, "LED configurado com sucesso.");
    return ESP_OK;
}

void set_led_static_color(uint8_t r, uint8_t g, uint8_t b) {
    current_color = (rgb){r, g, b};
    blink_activate = 0;
}

void set_led_blink_color(uint8_t r, uint8_t g, uint8_t b, uint16_t period_ms) {
    current_color = (rgb){r, g, b};
    blink_activate = 1;
    period = period_ms;
}

void led_rainbow_start() {
    // Se a tarefa já existe, não cria outra
    if (xRainbowTaskHandle != NULL) {
        return;
    }

    ESP_LOGI(TAG, "Iniciando modo Rainbow");

    // 1. Suspende a tarefa normal para ela não interferir no LED
    if (xMainLedTaskHandle != NULL) {
        vTaskSuspend(xMainLedTaskHandle);
    }

    // 2. Cria a tarefa Rainbow e guarda o Handle em xRainbowTaskHandle
    xTaskCreate(led_rainbow, "led_rainbow", 2048, NULL, 5, &xRainbowTaskHandle);
}

void led_rainbow_stop() {
    // Só tenta parar se a tarefa existir
    if (xRainbowTaskHandle != NULL) {
        ESP_LOGI(TAG, "Parando modo Rainbow");

        // 1. Apaga a tarefa Rainbow
        vTaskDelete(xRainbowTaskHandle);
        xRainbowTaskHandle = NULL;  // Marca como NULL para segurança

        // 2. Limpa o LED ou restaura a cor anterior (opcional, mas recomendado)
        // Aqui forçamos o LED a apagar ou voltar à cor configurada na variável
        // global
        led_strip_set_pixel(led_strip,
                            0,
                            current_color.red,
                            current_color.green,
                            current_color.blue);
        led_strip_refresh(led_strip);

        // 3. Retoma a tarefa normal
        if (xMainLedTaskHandle != NULL) {
            vTaskResume(xMainLedTaskHandle);
        }
    }
}