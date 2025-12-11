#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "cryptoservice.h"
#include "dht20.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_pm.h"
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
#include "uart.h"
#include "webservice.h"
#include "wifi.h"

#define USER_CONFIG_PATH "/sdcard/www/config.json"
#define DEFAULT_CONFIG_PATH "/sdcard/default_config.json"

// Globals
volatile global_data_t global_data;
volatile TaskHandle_t config_task_handle = NULL;

static const char* TAG = "main";
static const char* TAG_CONFIG = "config";

/*
 * Reads the configuration JSON from the SD card.
 * This function handles both boot-time loading (credentials + settings)
 * and runtime reloading (settings only).
 */
static bool process_config_file(char* ssid_out,
                                size_t ssid_len,
                                char* pass_out,
                                size_t pass_len) {
    const size_t buf_size = 2048;

    // 1. Allocate buffer on Heap to preserve Stack space
    char* json_buf = malloc(buf_size);
    if (!json_buf) {
        ESP_LOGE(TAG_CONFIG, "OOM: Failed to allocate config buffer");
        return false;
    }

    cJSON* root = NULL;

    // 2. Attempt to read the User Configuration file first
    sd_status_t st = sd_read_json_sync(
        USER_CONFIG_PATH, json_buf, buf_size, pdMS_TO_TICKS(2000), &root);

    // 3. Fallback: If User Config is missing/invalid, load the Factory Default
    if (st != SD_STATUS_OK) {
        ESP_LOGW(TAG_CONFIG, "User config missing/invalid. Using Default.");
        st = sd_read_json_sync(DEFAULT_CONFIG_PATH,
                               json_buf,
                               buf_size,
                               pdMS_TO_TICKS(2000),
                               &root);
    }

    // 4. Validate final result (if both failed, we cannot proceed)
    if (st != SD_STATUS_OK || root == NULL) {
        ESP_LOGE(TAG_CONFIG, "No valid config file found.");
        free(json_buf);
        if (root) cJSON_Delete(root);
        return false;
    }

    // 5. Parse Global Settings (Applied during both Boot and Runtime)
    // Directly updates the shared memory structure
    cJSON* j_period = cJSON_GetObjectItem(root, "sensor_period_s");
    if (cJSON_IsNumber(j_period)) {
        int val = (int)j_period->valuedouble;
        global_data.sensor_period_s = (val > 0) ? val : 60;
    }

    // 6. Parse Wi-Fi Credentials (Boot time only)
    // This block runs only if the caller provided output buffers
    if (ssid_out != NULL && pass_out != NULL) {
        cJSON* j_ssid = cJSON_GetObjectItem(root, "wifi_ssid");

        // Retrieve encrypted fields
        cJSON* j_iv = cJSON_GetObjectItem(root, "wifi_iv");
        cJSON* j_pass_enc = cJSON_GetObjectItem(root, "wifi_pass_enc");

        // Retrieve legacy field (Plain Text)
        cJSON* j_pass_plain = cJSON_GetObjectItem(root, "wifi_pass");

        if (cJSON_IsString(j_ssid) && j_ssid->valuestring != NULL) {
            strlcpy(ssid_out, j_ssid->valuestring, ssid_len);

            // 6a. Priority: Try Secure Decryption first
            if (cJSON_IsString(j_iv) && cJSON_IsString(j_pass_enc)) {
                uint8_t iv_bytes[16];
                uint8_t enc_bytes[128];
                uint8_t plain_bytes[128];

                crypto_hex_to_bytes(j_iv->valuestring, iv_bytes);
                crypto_hex_to_bytes(j_pass_enc->valuestring, enc_bytes);

                // Decrypt using AES
                int len =
                    crypto_aes_decrypt(iv_bytes,
                                       enc_bytes,
                                       strlen(j_pass_enc->valuestring) / 2,
                                       plain_bytes);

                if (len > 0) {
                    strlcpy(pass_out, (char*)plain_bytes, pass_len);
                    ESP_LOGI(TAG_CONFIG,
                             "Wi-Fi password decrypted successfully.");
                } else {
                    ESP_LOGE(TAG_CONFIG, "Failed to decrypt Wi-Fi password!");
                }
            }
            // 6b. Fallback: Use Plain Text (Insecure)
            // Useful if the user edited the JSON file manually on a PC
            else if (cJSON_IsString(j_pass_plain)) {
                strlcpy(pass_out, j_pass_plain->valuestring, pass_len);
                ESP_LOGW(TAG_CONFIG,
                         "Using plain text Wi-Fi password (Insecure).");
            }
        }
    }

    // 7. Cleanup memory (Crucial to prevent leaks)
    cJSON_Delete(root);
    free(json_buf);

    return true;
}

/*
 * Task responsible for hot-reloading configuration.
 * It waits for a signal from the WebServer before acting.
 */
static void config_task(void* pvParameters) {
    (void)pvParameters;

    while (1) {
        // 1. Block indefinitely until WebServer notifies that config changed
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        ESP_LOGI(TAG_CONFIG, "Reloading configuration (Runtime)...");

        // 2. Reload settings
        // We pass NULL for credentials because we don't change Wi-Fi at
        // runtime, we only want to update operational parameters (e.g.,
        // sensor_period_s).
        if (process_config_file(NULL, 0, NULL, 0)) {
            ESP_LOGI(TAG_CONFIG,
                     "Reload Complete. New Period: %d s",
                     global_data.sensor_period_s);
        }
    }
}

/* * Application Entry Point.
 * Orchestrates hardware initialization, network connection, and service
 * startup.
 */
void app_main(void) {
    ESP_ERROR_CHECK(init_led());

    // 1. Configure Logging Levels
    // Suppress verbose logs from Wi-Fi and TLS to keep the console clean
    esp_log_level_set("wifi", ESP_LOG_WARN);
    esp_log_level_set("esp_https_server", ESP_LOG_WARN);
    esp_log_level_set("esp_netif_lwip", ESP_LOG_WARN);

    // 2. Initialize System Globals
    global_data.sensor_period_s = 60;
    global_data.temperature = 0.0f;
    global_data.humidity = 0.0f;
    snprintf((char*)global_data.status_msg,
             sizeof(global_data.status_msg),
             "Booting...");

    // 3. Initialize Foundation Drivers (NVS, Power, UART)
    ESP_ERROR_CHECK(nvs_flash_init());

#if CONFIG_PM_ENABLE
    esp_pm_config_t pm_config = {
        .max_freq_mhz = 160,
        .min_freq_mhz = 40,  // Safe minimum for the crystal
        .light_sleep_enable = true};
    ESP_ERROR_CHECK(esp_pm_configure(&pm_config));
#endif

    ESP_ERROR_CHECK(uart_console_init());

    // 4. Initialize Storage (SD Card)
    ESP_LOGI(TAG, "Starting SD Service...");
    if (sd_service_init() != ESP_OK) {
        ESP_LOGE(TAG, "SD Service Failed. Restarting...");
        esp_restart();
    }
    vTaskDelay(pdMS_TO_TICKS(200));

    // ----------------------------------------------------------------
    // PHASE: CONFIGURATION & NETWORK
    // ----------------------------------------------------------------
    char ssid[33] = {0};
    char pass[65] = {0};
    bool online = false;

    ESP_LOGI(TAG, "Processing Configuration...");

    // 5. Load Config and Attempt Connection
    // We pass buffers here because we need the credentials immediately for
    // boot.
    if (process_config_file(ssid, sizeof(ssid), pass, sizeof(pass))) {
        if (strlen(ssid) > 0) {
            snprintf((char*)global_data.status_msg,
                     sizeof(global_data.status_msg),
                     "Connecting: %s",
                     ssid);
            ESP_LOGI(TAG, "Config loaded. Connecting to %s...", ssid);

            // Blocks until Connected or Failed (includes retries)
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

    // 6. Network Fallback
    // If connection failed or no config existed, start Access Point mode.
    if (!online) {
        snprintf((char*)global_data.status_msg,
                 sizeof(global_data.status_msg),
                 "Mode: AP Config");
        ESP_LOGI(TAG, "Starting AP Mode...");
        wifi_init_softap();
    }

    // ----------------------------------------------------------------
    // PHASE: SERVICES STARTUP
    // ----------------------------------------------------------------

    ESP_LOGI(TAG, "Starting Web Server...");
    if (start_webserver() == NULL) {
        ESP_LOGE(TAG, "Webserver failed.");
    } else {
        // 7. Determine IP Address for display
        esp_netif_ip_info_t ip_info;
        esp_netif_t* netif = NULL;

        if (online) {
            netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
        } else {
            netif = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
        }

        if (netif) {
            esp_netif_get_ip_info(netif, &ip_info);

            ESP_LOGI(TAG, "=================================================");
            ESP_LOGI(TAG, " DASHBOARD: https://" IPSTR, IP2STR(&ip_info.ip));
            ESP_LOGI(TAG, "=================================================");
        }
    }

    // 8. Create Background Tasks
    // Config task listens for changes from the WebServer
    xTaskCreate(config_task,
                "config_task",
                4096,
                NULL,
                5,
                (TaskHandle_t*)&config_task_handle);

    // 9. Initialize Peripherals (Display & Sensors)
    ESP_ERROR_CHECK(tft_init());
    tft_fill_screen(TFT_BLACK);

    ESP_ERROR_CHECK(dht20_init());
    ESP_ERROR_CHECK(init_sensor_logger());

    if (online) {
        mqtt_app_start();
    }

    ESP_LOGI(TAG, "System Ready.");

    // 10. Main Idle Loop
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(600000));
    }
}