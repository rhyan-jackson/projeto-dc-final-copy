#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_sleep.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"

// Componentes do Projeto
#include "cJSON.h"
#include "sdservice.h"
#include "shared.h"
#include "webservice.h"
#include "wifi.h"

// Periféricos (Assumindo que tens os headers)
#include "dht20.h"
#include "led.h"
#include "tft.h"
#include "mqtt_app.h"
#include "logger.h"

// --- Definições de Caminhos ---
#define USER_CONFIG_PATH "/sdcard/www/config.json"
#define DEFAULT_CONFIG_PATH "/sdcard/default_config.json"

// --- Variáveis Globais (Volatile para acesso seguro entre Tasks) ---
volatile global_data_t global_data;
volatile TaskHandle_t main_task_handle = NULL;
volatile TaskHandle_t config_task_handle = NULL;

static const char* TAG = "main";
static const char* TAG_CONFIG = "config";

/* ==========================================================================
   TASK: Configuração (Vigilante Inteligente)
   ========================================================================== */
static void config_task(void* pvParameters) {
    (void)pvParameters;

    char* json_buf = NULL;
    const size_t JSON_BUF_SIZE = 2048;
    cJSON* root = NULL;
    const char* source_path = NULL;
    sd_status_t st;
    bool first_read_done = false;

    // Tempo de espera padrão (longo se tudo ok, curto se erro)
    TickType_t wait_time = 0;

    ESP_LOGI(TAG_CONFIG, "Monitorizacao de config iniciada.");

    while (1) {
        // Bloqueia até notificação (Webserver) ou timeout (Recarregamento
        // periódico/Retry)
        ulTaskNotifyTake(pdTRUE, wait_time);

        // Aloca buffer
        json_buf = (char*)malloc(JSON_BUF_SIZE);
        if (!json_buf) {
            ESP_LOGE(TAG_CONFIG, "Sem RAM para config.");
            wait_time = pdMS_TO_TICKS(2000);  // Tenta de novo em 2s
            continue;
        }

        // --- TENTATIVA 1: Config do Usuário ---
        source_path = USER_CONFIG_PATH;
        st = sd_read_json_sync(
            source_path, json_buf, JSON_BUF_SIZE, pdMS_TO_TICKS(2000), &root);

        // --- LÓGICA DE DECISÃO ---

        // CASO 1: Cartão Removido (Fail-Fast)
        if (st == SD_STATUS_ERR_NOT_MOUNTED) {
            ESP_LOGW(TAG_CONFIG, "SD Card removido. Aguardando insercao...");
            snprintf((char*)global_data.status_msg,
                     sizeof(global_data.status_msg),
                     "NO SD CARD");

            // Limpeza
            if (root) {
                cJSON_Delete(root);
                root = NULL;
            }
            free(json_buf);

            // Backoff: Espera 5 segundos antes de verificar de novo
            // O sdservice recupera sozinho, nós só precisamos checar se já
            // voltou
            wait_time = pdMS_TO_TICKS(5000);
            continue;
        }

        // CASO 2: Arquivo não existe (Fallback)
        if (st == SD_STATUS_ERR_FILE_NOT_FOUND) {
            ESP_LOGW(TAG_CONFIG,
                     "Config User nao encontrada. Buscando Default...");

            source_path = DEFAULT_CONFIG_PATH;
            st = sd_read_json_sync(source_path,
                                   json_buf,
                                   JSON_BUF_SIZE,
                                   pdMS_TO_TICKS(2000),
                                   &root);

            if (st == SD_STATUS_ERR_FILE_NOT_FOUND) {
                ESP_LOGE(TAG_CONFIG,
                         "FALHA CRÍTICA: Nem User nem Default config existem!");
                snprintf((char*)global_data.status_msg,
                         sizeof(global_data.status_msg),
                         "NO CONFIG FILE");
                // Se o arquivo não está lá, não adianta tentar em 1s. Vamos
                // tentar em 10s.
                if (root) cJSON_Delete(root);
                free(json_buf);
                wait_time = pdMS_TO_TICKS(10000);
                continue;
            }
        }

        // CASO 3: Sucesso (User ou Default carregado)
        if (st == SD_STATUS_OK && root != NULL) {
            // -- Processar JSON --
            cJSON* smp = cJSON_GetObjectItem(root, "sensor_period_s");
            if (cJSON_IsNumber(smp) && smp->valuedouble > 0) {
                uint16_t period_s = (uint16_t)smp->valuedouble;
                if (period_s == 0) period_s = 1;
                global_data.sensor_period_s = period_s;
            }
            // ... (outros parsers) ...

            ESP_LOGI(TAG_CONFIG,
                     "Config aplicada: %s",
                     (strcmp(source_path, USER_CONFIG_PATH) == 0) ? "USER"
                                                                  : "DEFAULT");
            snprintf((char*)global_data.status_msg,
                     sizeof(global_data.status_msg),
                     "OK: %s",
                     (strcmp(source_path, USER_CONFIG_PATH) == 0) ? "USER"
                                                                  : "DEFAULT");

            cJSON_Delete(root);

            // Destrava a Main Task na primeira vez
            if (!first_read_done && main_task_handle != NULL) {
                xTaskNotifyGive(main_task_handle);
                first_read_done = true;
            }

            // Sucesso absoluto: Dormir por 2 minutos (ou até Webserver
            // notificar)
            wait_time = pdMS_TO_TICKS(2 * 60000);
        } else {
            // CASO 4: Outros erros (IO Genérico, JSON Inválido, Timeout)
            ESP_LOGE(TAG_CONFIG,
                     "Erro ao ler/parsear config: %s",
                     sd_status_str(st));
            snprintf((char*)global_data.status_msg,
                     sizeof(global_data.status_msg),
                     "ERR: %s",
                     sd_status_str(st));

            if (root) cJSON_Delete(root);
            wait_time = pdMS_TO_TICKS(5000);  // Tenta de novo em 5s
        }

        free(json_buf);
    }
}

/* ==========================================================================
   MAIN: Orquestração
   ========================================================================== */
void app_main(void) {
    // 1. Inicializar Globais com valores seguros (fail-safe)
    global_data.sensor_period_s = 60;  // Default seguro
    global_data.temperature = 0.0f;
    global_data.humidity = 0.0f;
    snprintf((char*)global_data.status_msg,
             sizeof(global_data.status_msg),
             "Inicializando...");

    main_task_handle = xTaskGetCurrentTaskHandle();

    // ------------------------------------------------------------
    // NÍVEL 0: Fundação (NVS) - Crítico
    // ------------------------------------------------------------
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
        ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);  // Aborta se falhar

    // ------------------------------------------------------------
    // NÍVEL 1: Sistema de Arquivos (SD) - Crítico
    // ------------------------------------------------------------
    ESP_LOGI(TAG, "Iniciando SD Service...");

    // 1. Inicia o Serviço (Cria a Task)
    if (sd_service_init() != ESP_OK) {
        ESP_LOGE(TAG, "ERRO: Falha ao alocar memória para o SD Service.");
        esp_restart();
    }

    // 2. CHECK DE HARDWARE (O "Probe")
    // Tentamos abrir um arquivo qualquer.
    // O sd_open_read_sync vai bloquear (esperar o Mutex) até a sdtask terminar
    // a primeira tentativa de mount.
    ESP_LOGI(TAG, "Verificando hardware do SD Card...");

    sd_file_handle_t probe_handle;
    sd_status_t probe_st =
        sd_open_read_sync("/sdcard/probe_boot.txt", &probe_handle);

    // Analisamos o resultado:
    // Se retornar FILE_NOT_FOUND, o cartão ESTÁ LÁ (Hardware OK), só o arquivo
    // que não existe. Se retornar OK, o cartão ESTÁ LÁ. Se retornar NOT_MOUNTED
    // ou IO_ERROR, o cartão NÃO ESTÁ LÁ.

    if (probe_st == SD_STATUS_ERR_NOT_MOUNTED || probe_st == SD_STATUS_ERR_IO) {
        ESP_LOGE(TAG,
                 "ERRO CRÍTICO: SD Card não detectado (Status: %s).",
                 sd_status_str(probe_st));
        ESP_LOGE(TAG, "Verifique se o cartão está inserido.");
        ESP_LOGE(TAG, "Reiniciando em 5 segundos...");
        vTaskDelay(pdMS_TO_TICKS(5000));
        esp_restart();
    }

    // Se abriu (improvável, mas possível), fechamos logo.
    if (probe_st == SD_STATUS_OK) {
        sd_close_sync(probe_handle);
    }

    ESP_LOGI(TAG, "Hardware SD confirmado com sucesso.");

    // ------------------------------------------------------------
    // NÍVEL 2: Conectividade e Interface - Crítico
    // ------------------------------------------------------------
    ESP_LOGI(TAG, "Iniciando Wi-Fi...");
    wifi_init_softap();  // Se falhar internamente, use ESP_ERROR_CHECK lá
                         // dentro

    ESP_LOGI(TAG, "Iniciando Web Server...");
    if (start_webserver() == NULL) {
        ESP_LOGE(TAG, "Falha ao iniciar WebServer. Reiniciando...");
        esp_restart();
    }

    // ------------------------------------------------------------
    // FASE DE CONFIGURAÇÃO (Sincronização)
    // ------------------------------------------------------------

    ESP_LOGI(TAG, "Aguardando primeira configuracao valida...");

    // Cria a task de config para ler o JSON
    TaskHandle_t temp_handle = NULL;
    xTaskCreate(config_task, "config_task", 4096, NULL, 5, &temp_handle);
    config_task_handle = temp_handle;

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

    ESP_ERROR_CHECK(dht20_init());

    ESP_LOGI(TAG, "Loop principal iniciado. Acesse https://192.168.4.1");

    // Loop infinito da Main (pode ser usado para lógica extra ou Watchdog)
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}