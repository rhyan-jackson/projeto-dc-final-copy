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
<<<<<<< HEAD
#include "mqtt_app.h"
=======
#include "logger.h"
>>>>>>> master

// --- Definições de Caminhos ---
#define USER_CONFIG_PATH    "/sdcard/www/config.json"
#define DEFAULT_CONFIG_PATH "/sdcard/default_config.json"

// --- Variáveis Globais (Volatile para acesso seguro entre Tasks) ---
volatile global_data_t global_data; 
volatile TaskHandle_t main_task_handle = NULL;
volatile TaskHandle_t config_task_handle = NULL;

static const char *TAG = "main";
static const char *TAG_CONFIG = "config";

/* ==========================================================================
   TASK: Configuração (Vigilante)
   Lê o arquivo de configuração quando necessário ou periodicamente e atualiza as variáveis globais
   ========================================================================== */
static void config_task(void *pvParameters)
{
    (void) pvParameters;
    
    char *json_buf = NULL;
    const size_t JSON_BUF_SIZE = 2048;

    cJSON *root = NULL;
    const char *source_path = NULL;
    sd_status_t st;
    bool first_read_done = false;

    ESP_LOGI(TAG_CONFIG, "Iniciando monitorizacao de configuracao (ciclo 1s)...");

    TickType_t wait_time = 0;

    while (1) {
        ulTaskNotifyTake(pdTRUE, wait_time);

        json_buf = (char *)malloc(JSON_BUF_SIZE);

        if (json_buf == NULL) {
            ESP_LOGE(TAG_CONFIG, "FALHA: Sem memoria RAM livre para ler config!");
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }

        // 1. Lógica de Fallback (Tenta User -> Falha -> Tenta Default)
        source_path = USER_CONFIG_PATH;
        st = sd_read_json_sync(source_path, json_buf, JSON_BUF_SIZE, pdMS_TO_TICKS(2000), &root);

        if (st != SD_STATUS_OK || root == NULL) {
            ESP_LOGW(TAG_CONFIG, "Config usuario falhou (%s). Tentando DEFAULT.", sd_status_str(st));
            
            source_path = DEFAULT_CONFIG_PATH;
            st = sd_read_json_sync(source_path, json_buf, JSON_BUF_SIZE, pdMS_TO_TICKS(2000), &root);
        }

        // 2. Processamento do JSON
        if (st == SD_STATUS_OK && root != NULL) {
            
            // A. Período do Sensor
            cJSON *smp = cJSON_GetObjectItem(root, "sensor_period_s");
            if (cJSON_IsNumber(smp) && smp->valuedouble > 0) {
                uint16_t period_s = (uint16_t) smp->valuedouble;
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
                ESP_LOGI(TAG_CONFIG, "Primeira config OK. Liberando a Main Task.");
                xTaskNotifyGive(main_task_handle);
                first_read_done = true;
            }

            wait_time = pdMS_TO_TICKS(5 * 60000);
        } 
        else {
            // Caso Crítico (dentro da task): Nem User nem Default funcionaram
            // ATUALIZADO: Log detalhado
            ESP_LOGE(TAG_CONFIG, "FALHA TOTAL: Nenhuma configuracao acessivel! (Erro: %s)", sd_status_str(st));
            snprintf((char*)global_data.status_msg, sizeof(global_data.status_msg), "ERRO: %s", sd_status_str(st));
            wait_time = pdMS_TO_TICKS(5000);
        }

        free(json_buf);
        json_buf = NULL;

        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    vTaskDelete(NULL);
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
    TaskHandle_t temp_handle = NULL;
    xTaskCreate(config_task, "config_task", 4096, NULL, 5, &temp_handle);
    config_task_handle = temp_handle;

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

    if (mqtt_app_start() != ESP_OK) {
        ESP_LOGE(TAG, "ERRO CRÍTICO: MQTT não iniciou. A reiniciar...");
        // Opcional: reiniciar o ESP se o MQTT for vital
        // esp_restart(); 
    } else {
        ESP_LOGI(TAG, "MQTT iniciado com sucesso");
    }
    
    ESP_ERROR_CHECK(dht20_init());

    ESP_ERROR_CHECK(init_sensor_logger());

    ESP_LOGI(TAG, "Loop principal iniciado. Acesse https://192.168.4.1");

    // Loop infinito da Main (pode ser usado para lógica extra ou Watchdog)
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}