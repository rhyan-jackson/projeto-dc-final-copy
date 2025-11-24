#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "nvs_flash.h"

// Componentes do Projeto
#include "cJSON.h"
#include "sdservice.h"
#include "wifi.h"
#include "webservice.h"
#include "shared.h"

// Periféricos (Assumindo que tens os headers)
#include "led.h"
#include "dht20.h"
#include "tft.h"

// --- Definições de Caminhos ---
#define LOG_PATH            "/sdcard/app.log"
#define USER_CONFIG_PATH    "/sdcard/www/config.json"
#define DEFAULT_CONFIG_PATH "/sdcard/default_config.json"

// --- Variáveis Globais (Volatile para acesso seguro entre Tasks) ---
volatile global_data_t global_data; 
volatile TaskHandle_t main_task_handle = NULL;

static const char *TAG = "MAIN";
static const char *TAG_CONFIG = "CONFIG";

/* ==========================================================================
   TASK: Configuração (Vigilante)
   Lê continuamente o arquivo de configuração e atualiza as variáveis globais
   ========================================================================== */
static void config_task(void *pvParameters)
{
    (void) pvParameters;
    
    char json_buf[2048];
    cJSON *root = NULL;
    const char *source_path = NULL;
    sd_status_t st;
    bool first_read_done = false;

    ESP_LOGI(TAG_CONFIG, "Iniciando monitorizacao de configuracao (ciclo 1s)...");

    while (1) {
        // 1. Lógica de Fallback (Tenta User -> Falha -> Tenta Default)
        source_path = USER_CONFIG_PATH;
        st = sd_read_json_sync(source_path, json_buf, sizeof(json_buf), pdMS_TO_TICKS(2000), &root);

        if (st != SD_STATUS_OK || root == NULL) {
            ESP_LOGW(TAG_CONFIG, "Config usuario falhou (%s). Tentando DEFAULT.", sd_status_str(st));
            
            source_path = DEFAULT_CONFIG_PATH;
            st = sd_read_json_sync(source_path, json_buf, sizeof(json_buf), pdMS_TO_TICKS(2000), &root);
        }

        // 2. Processamento do JSON
        if (st == SD_STATUS_OK && root != NULL) {
            
            // A. Período do Sensor
            cJSON *smp = cJSON_GetObjectItem(root, "sensor_period_s");
            if (cJSON_IsNumber(smp) && smp->valuedouble > 0) {
                uint32_t sampling_ms = (uint32_t) smp->valuedouble;
                uint16_t period_s = sampling_ms / 1000;
                if (period_s == 0) period_s = 1;

                global_data.sensor_period_s = period_s;
            }

            // Atualiza mensagem de status para o painel
            snprintf((char*)global_data.status_msg, sizeof(global_data.status_msg), 
            "Rodando config: %s", (strcmp(source_path, USER_CONFIG_PATH) == 0) ? "USER" : "DEFAULT");

            cJSON_Delete(root);
            root = NULL;

            // Notifica a Main Task apenas na primeira leitura bem sucedida
            if (!first_read_done && main_task_handle != NULL) {
                ESP_LOGI(TAG_CONFIG, ">> Primeira config OK. Liberando a Main Task.");
                xTaskNotifyGive(main_task_handle);
                first_read_done = true;
            }
        } 
        else {
            // Caso Crítico (dentro da task): Nem User nem Default funcionaram
            // ATUALIZADO: Log detalhado
            ESP_LOGE(TAG_CONFIG, "FALHA TOTAL: Nenhuma configuracao acessivel! (Erro: %s)", sd_status_str(st));
            snprintf((char*)global_data.status_msg, sizeof(global_data.status_msg), "ERRO: %s", sd_status_str(st));
        }

        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    vTaskDelete(NULL);
}

/* ==========================================================================
   TASK: Sensores
   Lê o DHT20 e atualiza as globais
   ========================================================================== */
static void sensor_task(void *pvParameters)
{
    (void) pvParameters;
    float temperature = 0.0f;
    float humidity = 0.0f;

    while (1) {
        // Lê o sensor
        esp_err_t err = dht20_read_auto(&temperature, &humidity);
        
        if (err == ESP_OK) {
            // Atualiza Quadro Branco Global
            global_data.temperature = temperature;
            global_data.humidity = humidity;
            ESP_LOGI("SENSOR", "DHT20: %.1f C, %.1f %%", temperature, humidity);
        } else {
            ESP_LOGE("SENSOR", "Falha leitura DHT20 (err=%d)", err);
            snprintf((char*)global_data.status_msg, sizeof(global_data.status_msg), "Erro Sensor");
        }

        // Usa o período definido dinamicamente pela config
        vTaskDelay(pdMS_TO_TICKS(global_data.sensor_period_s * 1000));
    }
}

/* ==========================================================================
   MAIN: Orquestração
   ========================================================================== */
void app_main(void)
{
    // 1. Inicializar Globais com valores seguros (fail-safe)
    global_data.sensor_period_s = 60; // Default seguro
    global_data.temperature = 0.0f;
    global_data.humidity = 0.0f;
    snprintf((char*)global_data.status_msg, sizeof(global_data.status_msg), "Inicializando...");

    main_task_handle = xTaskGetCurrentTaskHandle();

    // ------------------------------------------------------------
    // NÍVEL 0: Fundação (NVS) - Crítico
    // ------------------------------------------------------------
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
      ESP_ERROR_CHECK(nvs_flash_erase());
      ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret); // Aborta se falhar

    // ------------------------------------------------------------
    // NÍVEL 1: Sistema de Arquivos (SD) - Crítico
    // ------------------------------------------------------------
    ESP_LOGI(TAG, "Iniciando SD Service...");
    if (sd_service_init() != ESP_OK) {
        ESP_LOGE(TAG, "ERRO CRÍTICO: Falha no SD Card.");
        ESP_LOGE(TAG, "O sistema vai reiniciar em 5 segundos...");
        vTaskDelay(pdMS_TO_TICKS(5000));
        esp_restart(); // Sem SD, o projeto não serve para nada. Reboot.
    }
    sd_log_line_async(LOG_PATH, "BOOT: Sistema Iniciado");

    // ------------------------------------------------------------
    // NÍVEL 2: Conectividade e Interface - Crítico
    // ------------------------------------------------------------
    ESP_LOGI(TAG, "Iniciando Wi-Fi...");
    wifi_init_softap(); // Se falhar internamente, use ESP_ERROR_CHECK lá dentro

    ESP_LOGI(TAG, "Iniciando Web Server...");
    if (start_webserver() == NULL) {
        ESP_LOGE(TAG, "Falha ao iniciar WebServer. Reiniciando...");
        esp_restart();
    }

    // ------------------------------------------------------------
    // FASE DE CONFIGURAÇÃO (Sincronização)
    // ------------------------------------------------------------
    // Cria a task de config para ler o JSON
    xTaskCreate(config_task, "config_task", 4096, NULL, 5, NULL);

    ESP_LOGI(TAG, "Aguardando primeira configuracao valida...");
    
    // Espera até 10 segundos para receber a notificação da config_task
    if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10000)) == 0) {
        ESP_LOGW(TAG, "TIMEOUT: Configuração demorou muito ou falhou.");
        ESP_LOGW(TAG, "Seguindo com valores padrão hardcoded.");
        // Não reiniciamos, pois o sistema "sobrevive" com defaults
    } else {
        ESP_LOGI(TAG, "Configuração carregada com sucesso!");
    }

    // ------------------------------------------------------------
    // NÍVEL 3: Aplicação e Periféricos
    // ------------------------------------------------------------
    ESP_ERROR_CHECK(tft_backlight_init());
    init_led();
    
    ESP_ERROR_CHECK(dht20_init_auto());
    xTaskCreate(sensor_task, "sensor_task", 4096, NULL, 5, NULL);

    ESP_LOGI(TAG, "Loop principal iniciado. Acesse http://192.168.4.1");

    // Loop infinito da Main (pode ser usado para lógica extra ou Watchdog)
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}