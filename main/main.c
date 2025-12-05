#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "cryptoservice"
#include "dht20.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_sleep.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led.h"
#include "logger.h"
#include "mqtt_app.h"
#include "nvs_flash.h"
#include "sdservice.h"
#include "shared.h"
#include "tft.h"
#include "webservice.h"
#include "wifi.h"

#define USER_CONFIG_PATH "/sdcard/www/config.json"
#define DEFAULT_CONFIG_PATH "/sdcard/default_config.json"

// Globals
volatile global_data_t global_data;
volatile TaskHandle_t config_task_handle = NULL;

static const char* TAG = "main";
static const char* TAG_CONFIG = "config";

/* ==========================================================================
   CENTRALIZED CONFIGURATION LOGIC
   Reads JSON, updates Global Data, and optionally extracts Wi-Fi creds.

   Arguments:
   - ssid_out: Buffer to store SSID (pass NULL if not needed)
   - pass_out: Buffer to store Password (pass NULL if not needed)
   ========================================================================== */
static bool process_config_file(char* ssid_out,
                                size_t ssid_len,
                                char* pass_out,
                                size_t pass_len) {
    const size_t buf_size = 2048;
    // Allocate memory on Heap to save Stack space
    char* json_buf = malloc(buf_size);
    if (!json_buf) {
        ESP_LOGE(TAG_CONFIG, "OOM: Failed to allocate config buffer");
        return false;
    }

    cJSON* root = NULL;
    // 1. Try User Config first
    sd_status_t st = sd_read_json_sync(
        USER_CONFIG_PATH, json_buf, buf_size, pdMS_TO_TICKS(2000), &root);

    // 2. Fallback to Default (Only if User fails)
    if (st != SD_STATUS_OK) {
        ESP_LOGW(TAG_CONFIG, "User config missing/invalid. Using Default.");
        st = sd_read_json_sync(DEFAULT_CONFIG_PATH,
                               json_buf,
                               buf_size,
                               pdMS_TO_TICKS(2000),
                               &root);
    }

    // 3. Final Check
    if (st != SD_STATUS_OK || root == NULL) {
        ESP_LOGE(TAG_CONFIG, "No valid config file found.");
        free(json_buf);
        if (root) cJSON_Delete(root);
        return false;
    }

    // --- PARSE COMMON GLOBALS (Always runs) ---
    // This updates the shared memory directly
    cJSON* j_period = cJSON_GetObjectItem(root, "sensor_period_s");
    if (cJSON_IsNumber(j_period)) {
        int val = (int)j_period->valuedouble;
        global_data.sensor_period_s = (val > 0) ? val : 60;
    }

    // --- PARSE WI-FI (Conditional Logic) ---
    // Only runs if the caller provided valid buffers (Boot time)
    if (ssid_out != NULL && pass_out != NULL) {
        cJSON* j_ssid = cJSON_GetObjectItem(root, "wifi_ssid");

        // Campos Criptografados
        cJSON* j_iv = cJSON_GetObjectItem(root, "wifi_iv");
        cJSON* j_pass_enc = cJSON_GetObjectItem(root, "wifi_pass_enc");

        // Campo Legado (Texto Plano)
        cJSON* j_pass_plain = cJSON_GetObjectItem(root, "wifi_pass");

        if (cJSON_IsString(j_ssid) && j_ssid->valuestring != NULL) {
            strlcpy(ssid_out, j_ssid->valuestring, ssid_len);

            // Tenta Modo Seguro Primeiro
            if (cJSON_IsString(j_iv) && cJSON_IsString(j_pass_enc)) {
                uint8_t iv_bytes[16];
                uint8_t enc_bytes[128];
                uint8_t plain_bytes[128];

                crypto_hex_to_bytes(j_iv->valuestring, iv_bytes);
                crypto_hex_to_bytes(j_pass_enc->valuestring, enc_bytes);

                // Decifra
                int len =
                    crypto_aes_decrypt(iv_bytes,
                                       enc_bytes,
                                       strlen(j_pass_enc->valuestring) / 2,
                                       plain_bytes);

                if (len > 0) {
                    strlcpy(pass_out, (char*)plain_bytes, pass_len);
                    ESP_LOGI(TAG_CONFIG, "Senha Wi-Fi decifrada com sucesso.");
                } else {
                    ESP_LOGE(TAG_CONFIG, "Falha ao decifrar senha Wi-Fi!");
                }
            }
            // Fallback para Modo Inseguro (se user editou o arquivo
            // manualmente)
            else if (cJSON_IsString(j_pass_plain)) {
                strlcpy(pass_out, j_pass_plain->valuestring, pass_len);
                ESP_LOGW(TAG_CONFIG,
                         "Usando senha Wi-Fi em texto plano (Inseguro).");
            }
        }

        // Cleanup
        cJSON_Delete(root);
        free(json_buf);

        // Returns true if file read was successful
        return true;
    }

    /* ==========================================================================
       TASK: Runtime Configuration
       Waits for WebServer notification -> Reloads Globals -> Sleeps
       ==========================================================================
     */
    static void config_task(void* pvParameters) {
        (void)pvParameters;

        while (1) {
            // Wait indefinitely for WebServer notification (Save button)
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            ESP_LOGI(TAG_CONFIG, "Reloading configuration (Runtime)...");

            // CALL SHARED LOGIC: Pass NULL because we don't need SSID/Pass at
            // runtime We only want to update global_data.sensor_period_s
            if (process_config_file(NULL, 0, NULL, 0)) {
                ESP_LOGI(TAG_CONFIG,
                         "Reload Complete. New Period: %d s",
                         global_data.sensor_period_s);
            }
        }
    }

    /* ==========================================================================
       MAIN APPLICATION
       ==========================================================================
     */
    void app_main(void) {
        ESP_ERROR_CHECK(init_led());

        // Desativa logs informativos do Wi-Fi, mostrando apenas Avisos e Erros
        esp_log_level_set("wifi", ESP_LOG_WARN);

        // Desativar logs chatos de handshake TLS e TCP/IP que aparecem no
        // seu log
        esp_log_level_set("esp_https_server", ESP_LOG_WARN);
        esp_log_level_set("esp_netif_lwip", ESP_LOG_WARN);

        // 1. Initialize Globals
        global_data.sensor_period_s = 60;
        global_data.temperature = 0.0f;
        global_data.humidity = 0.0f;
        snprintf((char*)global_data.status_msg,
                 sizeof(global_data.status_msg),
                 "Booting...");

        // 2. Foundation Init
        ESP_ERROR_CHECK(nvs_flash_init());

        ESP_LOGI(TAG, "Starting SD Service...");
        if (sd_service_init() != ESP_OK) {
            ESP_LOGE(TAG, "SD Service Failed. Restarting...");
            esp_restart();
        }
        vTaskDelay(pdMS_TO_TICKS(200));  // Stabilization delay

        // ----------------------------------------------------------------
        // CONFIGURATION & WI-FI PHASE
        // ----------------------------------------------------------------
        char ssid[33] = {0};
        char pass[65] = {0};
        bool online = false;

        ESP_LOGI(TAG, "Processing Configuration...");

        // CALL SHARED LOGIC: Pass buffers because we NEED credentials now
        // (Boot)
        if (process_config_file(ssid, sizeof(ssid), pass, sizeof(pass))) {
            // If we got an SSID from the JSON, try to connect
            if (strlen(ssid) > 0) {
                snprintf((char*)global_data.status_msg,
                         sizeof(global_data.status_msg),
                         "Connecting: %s",
                         ssid);
                ESP_LOGI(TAG, "Config loaded. Connecting to %s...", ssid);

                // This function blocks until Connected or Failed (3 retries)
                if (wifi_init_sta(ssid, pass) == ESP_OK) {
                    online = true;
                    snprintf((char*)global_data.status_msg,
                             sizeof(global_data.status_msg),
                             "Online: %s",
                             ssid);
                    ESP_LOGI(TAG, "Wi-Fi Connected!");
                } else {
                    ESP_LOGW(TAG, "Wi-Fi Connection Failed.");
                }
            } else {
                ESP_LOGW(TAG, "No SSID in config file.");
            }
        }

        // Fallback logic
        if (!online) {
            snprintf((char*)global_data.status_msg,
                     sizeof(global_data.status_msg),
                     "Mode: AP Config");
            ESP_LOGI(TAG, "Starting AP Mode...");
            wifi_init_softap();
        }

        // ----------------------------------------------------------------
        // START SERVICES
        // ----------------------------------------------------------------

        ESP_LOGI(TAG, "Starting Web Server...");
        if (start_webserver() == NULL) {
            ESP_LOGE(TAG, "Webserver failed.");
        } else {
            // --- COLAR ISTO AQUI ---
            esp_netif_ip_info_t ip_info;
            esp_netif_t* netif = NULL;

            // Tenta pegar a interface Station (Online) ou AP (Fallback)
            if (online) {
                netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
            } else {
                netif = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
            }

            if (netif) {
                esp_netif_get_ip_info(netif, &ip_info);

                // Log Bonito no Terminal
                ESP_LOGI(TAG,
                         "=================================================");
                ESP_LOGI(
                    TAG, " DASHBOARD: https://" IPSTR, IP2STR(&ip_info.ip));
                ESP_LOGI(TAG,
                         "=================================================");

                // Atualiza a msg de status global (para o display/sensor)
                // snprintf((char*)global_data.status_msg,
                //          sizeof(global_data.status_msg),
                //          "IP: " IPSTR,
                //          IP2STR(&ip_info.ip));
            }
        }

        // Create the task responsible for future reloads
        xTaskCreate(config_task,
                    "config_task",
                    4096,
                    NULL,
                    5,
                    (TaskHandle_t*)&config_task_handle);

        ESP_ERROR_CHECK(tft_backlight_init());
        ESP_ERROR_CHECK(dht20_init());
        ESP_ERROR_CHECK(init_sensor_logger());

        if (online) {
            mqtt_app_start();
        }

        ESP_LOGI(TAG, "System Ready.");

        while (1) {
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }