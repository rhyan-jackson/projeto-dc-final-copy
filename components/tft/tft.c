#include "tft.h"
#include "driver/ledc.h"
#include "esp_adc/adc_oneshot.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "led.h" // ADICIONADO: Necessário para reportar o estado ao LED

static const char *TAG = "TFT_BL";

// Configurações fixas
#define TFT_PWM_GPIO     GPIO_NUM_10
#define TFT_PWM_CHANNEL  LEDC_CHANNEL_0
#define TFT_PWM_TIMER    LEDC_TIMER_0
#define TFT_PWM_MODE     LEDC_LOW_SPEED_MODE
#define TFT_PWM_FREQ     5000
#define TFT_PWM_RES      LEDC_TIMER_13_BIT
#define TFT_ADC_CHANNEL ADC_CHANNEL_0 // GPIO0 (check pin mapping for ESP32-C6)
#define TFT_ADC_UNIT ADC_UNIT_1 // Use ADC1
#define TFT_ADC_ATTEN ADC_ATTEN_DB_12 // 12 dB, ~1.1 V full-scale

// ADC Oneshot driver handle
adc_oneshot_unit_handle_t tft_adc1_handle;

esp_err_t tft_backlight_init(void)
{
    esp_err_t ret;

    // Configura timer PWM
    ledc_timer_config_t ledc_timer = {
        .speed_mode = TFT_PWM_MODE,
        .timer_num = TFT_PWM_TIMER,
        .duty_resolution = TFT_PWM_RES,
        .freq_hz = TFT_PWM_FREQ,
        .clk_cfg = LEDC_AUTO_CLK
    };
    ret = ledc_timer_config(&ledc_timer);
    if (ret != ESP_OK) return ret;

    // Configura canal PWM
    ledc_channel_config_t ledc_channel = {
        .gpio_num = TFT_PWM_GPIO,
        .speed_mode = TFT_PWM_MODE,
        .channel = TFT_PWM_CHANNEL,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = TFT_PWM_TIMER,
        .duty = 0,
        .hpoint = 0
    };
    ret = ledc_channel_config(&ledc_channel);
    if (ret != ESP_OK) return ret;

    adc_oneshot_unit_init_cfg_t init_config1 = {
        .unit_id = TFT_ADC_UNIT,
    };

    ret = adc_oneshot_new_unit(&init_config1, &tft_adc1_handle);
    if (ret != ESP_OK) return ret;

    // Configure channel
    adc_oneshot_chan_cfg_t config = {
        .atten = TFT_ADC_ATTEN,
        .bitwidth = ADC_BITWIDTH_DEFAULT, // default = 12-bit
    };
    ret = adc_oneshot_config_channel(tft_adc1_handle, TFT_ADC_CHANNEL, &config);
    if (ret != ESP_OK) return ret;

    // Cria task automática
    if (xTaskCreate(tft_backlight_task, "tft_backlight_task", 2048, NULL, 5, NULL) != pdPASS) {
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "TFT backlight initialized");
    return ESP_OK;
}

void tft_backlight_task(void *pvParameters)
{
    uint32_t max_duty = (1 << TFT_PWM_RES) - 1;

    while (1) {
        int adc_raw = 0;
        esp_err_t ret = adc_oneshot_read(tft_adc1_handle, TFT_ADC_CHANNEL, &adc_raw);

        if (ret == ESP_OK) {
            // Mapeia adc_raw [0, 4095] para duty [0, max_duty]
            uint32_t duty = ((uint32_t)adc_raw) * max_duty / 4095;
            if (duty < (max_duty * 0.02)) duty = max_duty * 0.02; // 2% mínimo

            ledc_set_duty(TFT_PWM_MODE, TFT_PWM_CHANNEL, duty);
            ledc_update_duty(TFT_PWM_MODE, TFT_PWM_CHANNEL);

            ESP_LOGD(TAG, "ADC: %d | Duty: %d", adc_raw, duty);
        } else {
            ESP_LOGW(TAG, "Falha ao ler ADC!");
            
            // ADICIONADO: Se falhou a leitura, reporta estado ERRO (Vermelho)
            led_report_state(LED_STATE_ERROR);
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}