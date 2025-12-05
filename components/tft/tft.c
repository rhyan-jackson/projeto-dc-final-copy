#include "tft.h"
#include "st7735.h"
#include "driver/ledc.h"
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"
#include "led.h" 
#include "graph.h"
#include "shared.h"
#include <stdio.h>

// --- INCLUIR A TUA IMAGEM ---
#include "logo.h"

static const char *TAG = "TFT_MGR";

#define INPUT_GPIO GPIO_NUM_9

// --- Definições de Pinos e Hardware ---
#define TFT_MOSI_PIN     GPIO_NUM_19
#define TFT_SCLK_PIN     GPIO_NUM_21
#define TFT_CS_PIN       GPIO_NUM_22
#define TFT_DC_PIN       GPIO_NUM_2
#define TFT_RST_PIN      GPIO_NUM_3
#define TFT_SPI_HOST     SPI2_HOST

// --- Configurações do Backlight ---
#define TFT_PWM_GPIO     GPIO_NUM_10
#define TFT_PWM_CHANNEL  LEDC_CHANNEL_0
#define TFT_PWM_TIMER    LEDC_TIMER_0
#define TFT_PWM_MODE     LEDC_LOW_SPEED_MODE
#define TFT_PWM_FREQ     5000
#define TFT_PWM_RES      LEDC_TIMER_13_BIT
#define TFT_ADC_CHANNEL  ADC_CHANNEL_0 
#define TFT_ADC_UNIT     ADC_UNIT_1 
#define TFT_ADC_ATTEN    ADC_ATTEN_DB_12 

// Variáveis globais internas
adc_oneshot_unit_handle_t tft_adc1_handle = NULL;
bool auto_brightness_enabled = false;

// Variáveis para o Botão e Interface
extern volatile global_data_t global_data;
static QueueHandle_t gpio_evt_queue = NULL;

// ESTADO: false = GRÁFICO, true = IMAGEM
static volatile bool show_image_mode = false; 

// ISR handler
static void IRAM_ATTR gpio_isr_handler(void *arg)
{
    uint32_t gpio_num = (uint32_t) arg;
    xQueueSendFromISR(gpio_evt_queue, &gpio_num, NULL);
}

// Tarefa que processa o botão
static void gpio_task(void *arg)
{
    uint32_t io_num;
    TickType_t last_press_time = 0;

    for(;;) {
        if (xQueueReceive(gpio_evt_queue, &io_num, portMAX_DELAY)) {
            TickType_t now = xTaskGetTickCount();
            if ((now - last_press_time) > pdMS_TO_TICKS(200)) {
                // Inverte o estado (Toggle)
                show_image_mode = !show_image_mode;
                ESP_LOGI(TAG, "Botão pressionado. Modo Imagem: %d", show_image_mode);
                last_press_time = now;
            }
        }
    }
}

// --- Função Auxiliar para Desenhar Imagem ---
// --- Função Auxiliar para Desenhar Imagem ---
void tft_draw_image(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const uint16_t *data) {
    for (uint16_t row = 0; row < h; row++) {
        for (uint16_t col = 0; col < w; col++) {
            
            // 1. Ler a cor original
            uint16_t color = data[row * w + col];
            
            // 2. CORREÇÃO DE PELE CINZA (R <-> B Swap)
            // Extrair os canais (R: 5 bits, G: 6 bits, B: 5 bits)
            uint16_t r = (color >> 11) & 0x1F;
            uint16_t g = (color >> 5)  & 0x3F;
            uint16_t b =  color        & 0x1F;
            
            // Montar de novo trocando o R pelo B
            // Formato: [BBBGGGGGGRRR] em vez de [RRRGGGGGGBBB]
            uint16_t bgr_color = (b << 11) | (g << 5) | r;

            st7735_draw_pixel(x + col, y + row, bgr_color);
        }
    }
}
/* ==========================================================================
   TAREFA DE DISPLAY (GESTOR DE VISTAS)
   ========================================================================== */
static void tft_graph_task(void *pvParameters) {
    
    // 1. ESPERA DE ESTABILIZAÇÃO
    vTaskDelay(pdMS_TO_TICKS(500));

    // 2. FORÇA O DESENHO NA PRIMEIRA VOLTA
    bool current_mode = show_image_mode;
    bool last_mode = !current_mode; 

    while (1) {
        // Atualiza a leitura do modo
        current_mode = show_image_mode;

        // 3. LÓGICA DE MUDANÇA DE ECRÃ (Prioridade Máxima)
        if (current_mode != last_mode) {
            
            tft_fill_screen(TFT_BLACK);

            if (current_mode == false) {
                // --- MODO GRÁFICO ---
                graph_draw_axes();
            } else {
                // --- MODO IMAGEM ---
                int x_pos = (160 - logo_width) / 2;
                int y_pos = (80 - logo_height) / 2;
                if (x_pos < 0) x_pos = 0;
                if (y_pos < 0) y_pos = 0;
                tft_draw_image(x_pos, y_pos, logo_width, logo_height, logo_data);
            }

            last_mode = current_mode;
            
            // Se mudou de ecrã, não queremos esperar 1 segundo! 
            // Queremos processar o próximo estado imediatamente.
            continue; 
        }

        // 4. ATUALIZAÇÃO CONTÍNUA (Só no gráfico)
        if (current_mode == false) {
            float t = global_data.temperature;
            float h = global_data.humidity;

            graph_plot_point(t, h);

            // Barra de Status
            tft_fill_rect(0, 65, 160, 15, TFT_BLACK); 
            tft_write(2, 68, (char*)global_data.status_msg, TFT_WHITE, TFT_BLACK, 1);
        }

        // 5. SMART DELAY (A Correção do Lag)
        // Em vez de dormir 1000ms seguidos, dormimos 10x 100ms.
        // Se alguém clicar no botão a meio, saímos imediatamente.
        for (int i = 0; i < 10; i++) {
            vTaskDelay(pdMS_TO_TICKS(100)); // Espera 100ms
            
            // Verifica se o botão foi pressionado AGORA
            if (show_image_mode != last_mode) {
                break; // Sai do loop de espera imediatamente!
            }
        }
    }
}

esp_err_t tft_init(void)
{
    esp_err_t ret;

    // --- Configuração do Botão ---
    gpio_config_t io_conf = {
        .pin_bit_mask = 1ULL << INPUT_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_NEGEDGE 
    };
    gpio_config(&io_conf);

    gpio_evt_queue = xQueueCreate(10, sizeof(uint32_t));
    xTaskCreate(gpio_task, "gpio_task", 2048, NULL, 10, NULL);
    gpio_install_isr_service(0);
    gpio_isr_handler_add(INPUT_GPIO, gpio_isr_handler, (void*) INPUT_GPIO);

    ESP_LOGI(TAG, "Iniciando subsistema TFT...");

    st7735_config_t disp_cfg = {
        .mosi_io_num = TFT_MOSI_PIN,
        .sclk_io_num = TFT_SCLK_PIN,
        .cs_io_num = TFT_CS_PIN,
        .dc_io_num = TFT_DC_PIN,
        .rst_io_num = TFT_RST_PIN,
        .bl_io_num = -1, 
        .host_id = TFT_SPI_HOST
    };

    ret = st7735_init(&disp_cfg);
    if (ret != ESP_OK) return ret;

    st7735_set_rotation(3);

    ret = tft_backlight_init();
    if (ret != ESP_OK) return ret;

    // Inicia a tarefa de gestão do display
    xTaskCreate(tft_graph_task, "tft_graph", 4096, NULL, 5, NULL);

    ESP_LOGI(TAG, "TFT Inicializado com sucesso.");
    return ESP_OK;
}

// --- Wrappers ---
void tft_fill_screen(uint16_t color) { st7735_fill_screen(color); }
void tft_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color) { st7735_fill_rect(x, y, w, h, color); }
void tft_write(uint16_t x, uint16_t y, const char *text, uint16_t color, uint16_t bg, uint8_t size) { st7735_draw_string(x, y, text, color, bg, size); }
void tft_pixel(uint16_t x, uint16_t y, uint16_t color) { st7735_draw_pixel(x, y, color); }

// --- Funções de Backlight ---
esp_err_t tft_backlight_init(void)
{
    esp_err_t ret;
    if (TFT_PWM_GPIO == GPIO_NUM_10) gpio_reset_pin(TFT_PWM_GPIO);

    ledc_timer_config_t ledc_timer = {
        .speed_mode = TFT_PWM_MODE,
        .timer_num = TFT_PWM_TIMER,
        .duty_resolution = TFT_PWM_RES,
        .freq_hz = TFT_PWM_FREQ,
        .clk_cfg = LEDC_AUTO_CLK
    };
    ret = ledc_timer_config(&ledc_timer);
    if (ret != ESP_OK) return ret;

    ledc_channel_config_t ledc_channel = {
        .gpio_num = TFT_PWM_GPIO,
        .speed_mode = TFT_PWM_MODE,
        .channel = TFT_PWM_CHANNEL,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = TFT_PWM_TIMER,
        .duty = 4000, 
        .hpoint = 0
    };
    ret = ledc_channel_config(&ledc_channel);
    if (ret != ESP_OK) return ret;

    ESP_LOGI(TAG, "Tentando configurar ADC para auto-brilho...");
    adc_oneshot_unit_init_cfg_t init_config1 = { .unit_id = TFT_ADC_UNIT };
    ret = adc_oneshot_new_unit(&init_config1, &tft_adc1_handle);
    
    if (ret == ESP_OK) {
        adc_oneshot_chan_cfg_t config = { .atten = TFT_ADC_ATTEN, .bitwidth = ADC_BITWIDTH_DEFAULT };
        ret = adc_oneshot_config_channel(tft_adc1_handle, TFT_ADC_CHANNEL, &config);
        
        if (ret == ESP_OK) {
            auto_brightness_enabled = true;
            xTaskCreate(tft_backlight_task, "tft_backlight_task", 2048, NULL, 5, NULL);
        }
    } else {
        ESP_LOGW(TAG, "ADC indisponível. Auto-brilho desativado.");
        ledc_set_duty(TFT_PWM_MODE, TFT_PWM_CHANNEL, (1 << TFT_PWM_RES) - 1);
        ledc_update_duty(TFT_PWM_MODE, TFT_PWM_CHANNEL);
    }
    return ESP_OK;
}

void tft_backlight_task(void *pvParameters)
{
    uint32_t max_duty = (1 << TFT_PWM_RES) - 1;
    while (1) {
        if (auto_brightness_enabled && tft_adc1_handle != NULL) {
            int adc_raw = 0;
            if (adc_oneshot_read(tft_adc1_handle, TFT_ADC_CHANNEL, &adc_raw) == ESP_OK) {
                uint32_t duty = ((uint32_t)adc_raw) * max_duty / 4095;
                if (duty < (max_duty * 0.05)) duty = max_duty * 0.05;
                ledc_set_duty(TFT_PWM_MODE, TFT_PWM_CHANNEL, duty);
                ledc_update_duty(TFT_PWM_MODE, TFT_PWM_CHANNEL);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}