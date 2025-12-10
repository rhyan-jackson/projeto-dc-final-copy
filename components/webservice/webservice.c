#include "webservice.h"

#include <stdlib.h>
#include <string.h>
#include <sys/param.h>
#include <ctype.h>

#include "cJSON.h"
#include "cryptoservice.h"
#include "esp_app_format.h"
#include "esp_chip_info.h"
#include "esp_https_server.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "sdkconfig.h"
#include "sdservice.h"
#include "shared.h"

static const char* TAG = "webserver";
#define SCRATCH_BUFSIZE 2048

#ifndef CONFIG_WEB_SERVER_STACK_SIZE
#define CONFIG_WEB_SERVER_STACK_SIZE 8192
#endif
#ifndef CONFIG_WEB_SERVER_MAX_UPLOAD_SIZE
#define CONFIG_WEB_SERVER_MAX_UPLOAD_SIZE 4096
#endif

extern const unsigned char cacert_pem_start[] asm("_binary_cacert_pem_start");
extern const unsigned char cacert_pem_end[] asm("_binary_cacert_pem_end");
extern const unsigned char prvtkey_pem_start[] asm("_binary_prvtkey_pem_start");
extern const unsigned char prvtkey_pem_end[] asm("_binary_prvtkey_pem_end");

extern volatile global_data_t global_data;
extern volatile TaskHandle_t config_task_handle;

/* ==========================================================================
   HANDLER API: System Info (JSON)
   ========================================================================== */
static esp_err_t system_info_get_handler(httpd_req_t* req) {
    esp_chip_info_t chip_info;
    esp_chip_info(&chip_info);
    cJSON* root = cJSON_CreateObject();

    // Stats
    uint32_t free_heap = esp_get_free_heap_size();
    uint32_t total_heap = heap_caps_get_total_size(MALLOC_CAP_DEFAULT);
    cJSON_AddNumberToObject(root, "uptime", esp_timer_get_time() / 1000000);
    cJSON_AddNumberToObject(root, "total_heap", total_heap);
    cJSON_AddNumberToObject(root, "used_heap", total_heap - free_heap);

    // Sensors
    cJSON_AddNumberToObject(root, "temperatura", global_data.temperature);
    cJSON_AddNumberToObject(root, "humidade", global_data.humidity);
    cJSON_AddStringToObject(root, "status_msg", (char*)global_data.status_msg);
    cJSON_AddNumberToObject(root, "sensor_period", global_data.sensor_period_s);

    // SD Card
    cJSON_AddBoolToObject(root, "sd_mounted", global_data.sd_mounted);
    cJSON_AddNumberToObject(root, "sd_free_mb", global_data.sd_free_mb);
    cJSON_AddNumberToObject(root, "sd_total_mb", global_data.sd_total_mb);
    cJSON_AddNumberToObject(root, "sd_log_entries", global_data.sd_log_entries);

    // MQTT
    cJSON_AddBoolToObject(root, "mqtt_connected", global_data.mqtt_connected);
    cJSON_AddNumberToObject(root, "mqtt_sent", global_data.mqtt_sent_count);
    cJSON_AddNumberToObject(root, "mqtt_errors", global_data.mqtt_error_count);
    cJSON_AddNumberToObject(root, "mqtt_queue", global_data.mqtt_queue_depth);

    // Network (Read from global_data)
    cJSON_AddStringToObject(root, "ip_sta", (char*)global_data.wifi_sta_ip);
    cJSON_AddStringToObject(root, "ip_ap", (char*)global_data.wifi_ap_ip);
    cJSON_AddNumberToObject(root, "ap_clients", global_data.wifi_ap_clients);
    cJSON_AddNumberToObject(root, "wifi_rssi", global_data.wifi_rssi);
    cJSON_AddBoolToObject(root, "wifi_is_station", global_data.wifi_is_station);
    cJSON_AddBoolToObject(root, "wifi_is_softap", global_data.wifi_is_softap);

    // Firmware Info & UID
    const esp_app_desc_t* app = esp_app_get_description();
    cJSON_AddStringToObject(root, "firmware_ver", app->version);
    cJSON_AddStringToObject(root, "project_name", app->project_name);

    uint8_t mac[6];
    char mac_str[18];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(mac_str,
             18,
             "%02X:%02X:%02X:%02X:%02X:%02X",
             mac[0],
             mac[1],
             mac[2],
             mac[3],
             mac[4],
             mac[5]);
    cJSON_AddStringToObject(root, "uid", mac_str);

    // Send
    const char* json_res = cJSON_PrintUnformatted(root);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, json_res, strlen(json_res));
    free((void*)json_res);
    cJSON_Delete(root);
    return ESP_OK;
}

/* ==========================================================================
   HANDLER GET: Static Files
   ========================================================================== */
static esp_err_t file_get_handler(httpd_req_t* req) {
    char filepath[CONFIG_HTTPD_MAX_URI_LEN + 32];
    bool is_config_request = false;

    if (strcmp(req->uri, "/") == 0) {
        snprintf(filepath, sizeof(filepath), "/sdcard/www/index.html");
    } else if (strcmp(req->uri, "/config.json") == 0) {
        snprintf(filepath, sizeof(filepath), "/sdcard/www/config.json");
        is_config_request = true;
    } else {
        snprintf(filepath, sizeof(filepath), "/sdcard/www%s", req->uri);
    }

    sd_file_handle_t file_handle;
    sd_status_t status = sd_open_read_sync(filepath, &file_handle);

    // Fallback to default if user config missing
    if (status != SD_STATUS_OK && is_config_request) {
        snprintf(filepath, sizeof(filepath), "/sdcard/default_config.json");
        status = sd_open_read_sync(filepath, &file_handle);
    }

    if (status != SD_STATUS_OK) {
        httpd_resp_send_404(req);
        return ESP_FAIL;
    }

    const char* type = "text/plain";
    if (strstr(filepath, ".html"))
        type = "text/html";
    else if (strstr(filepath, ".css"))
        type = "text/css";
    else if (strstr(filepath, ".js"))
        type = "application/javascript";
    else if (strstr(filepath, ".json"))
        type = "application/json";
    else if (strstr(filepath, ".png"))
        type = "image/png";
    else if (strstr(filepath, ".ico"))
        type = "image/x-icon";

    httpd_resp_set_type(req, type);

    char* chunk = malloc(SCRATCH_BUFSIZE);
    if (!chunk) {
        sd_close_sync(file_handle);
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    size_t bytes_read = 0;
    do {
        status = sd_read_chunk_sync(
            file_handle, chunk, SCRATCH_BUFSIZE, &bytes_read);
        if (status == SD_STATUS_OK && bytes_read > 0) {
            if (httpd_resp_send_chunk(req, chunk, bytes_read) != ESP_OK) {
                sd_close_sync(file_handle);
                free(chunk);
                return ESP_FAIL;
            }
        }
    } while (status == SD_STATUS_OK && bytes_read > 0);

    sd_close_sync(file_handle);
    free(chunk);
    httpd_resp_send_chunk(req, NULL, 0);
    return ESP_OK;
}

/* ==========================================================================
   HANDLER POST: Save Config (Com Lógica de Merge)
   ========================================================================== */
static esp_err_t data_post_handler(httpd_req_t* req) {
    // 1. Receber dados do Browser (Upload)
    if (req->content_len > CONFIG_WEB_SERVER_MAX_UPLOAD_SIZE) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    char* upload_buf = malloc(req->content_len + 1);
    if (!upload_buf) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    int ret = httpd_req_recv(req, upload_buf, req->content_len);
    if (ret <= 0) {
        free(upload_buf);
        return ESP_FAIL;
    }
    upload_buf[ret] = '\0';

    cJSON* json_incoming = cJSON_Parse(upload_buf);
    free(upload_buf);  // Já temos o objeto JSON, libera buffer bruto

    if (!json_incoming) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    // 2. Carregar Configuração Atual do SD (para não perder o que já existe)
    cJSON* json_current = NULL;
    char* sd_buf = malloc(2048);  // Buffer temporário para leitura
    if (sd_buf) {
        if (sd_read_json_sync("/sdcard/www/config.json",
                              sd_buf,
                              2048,
                              pdMS_TO_TICKS(1000),
                              &json_current) != SD_STATUS_OK) {
            // Se não existe arquivo anterior, cria um novo vazio para começar
            json_current = cJSON_CreateObject();
        }
        free(sd_buf);
    } else {
        // Falha de memória grave
        cJSON_Delete(json_incoming);
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    // 3. Lógica de MERGE e CRIPTOGRAFIA
    bool needs_restart = false;
    bool config_changed = false;

    // --- A. Atualiza SSID ---
    cJSON* new_ssid = cJSON_GetObjectItem(json_incoming, "wifi_ssid");
    if (cJSON_IsString(new_ssid)) {
        // Verifica se mudou em relação ao atual no disco
        cJSON* old_ssid = cJSON_GetObjectItem(json_current, "wifi_ssid");
        if (!old_ssid ||
            strcmp(new_ssid->valuestring, old_ssid->valuestring) != 0) {
            cJSON_ReplaceItemInObject(
                json_current, "wifi_ssid", cJSON_Duplicate(new_ssid, true));
            if (!old_ssid)
                cJSON_AddStringToObject(
                    json_current,
                    "wifi_ssid",
                    new_ssid->valuestring);  // Caso replace falhe se não existe
            needs_restart = true;
            config_changed = true;
        }
    }

    // --- B. Atualiza Senha (COM CRIPTOGRAFIA) ---
    cJSON* new_pass = cJSON_GetObjectItem(json_incoming, "wifi_pass");
    // Só processa se o usuário digitou algo (string não vazia)
    if (cJSON_IsString(new_pass) && strlen(new_pass->valuestring) > 0) {
        uint8_t iv[16];
        uint8_t enc_pass[128];
        char iv_hex[33];
        char pass_hex[257];

        // Cifra
        crypto_generate_iv(iv);
        int len = crypto_aes_encrypt(iv,
                                     (uint8_t*)new_pass->valuestring,
                                     strlen(new_pass->valuestring),
                                     enc_pass,
                                     sizeof(enc_pass));

        if (len > 0) {
            crypto_bytes_to_hex(iv, 16, iv_hex);
            crypto_bytes_to_hex(enc_pass, len, pass_hex);

            // Remove campos antigos (se houver)
            if (cJSON_HasObjectItem(json_current, "wifi_pass"))
                cJSON_DeleteItemFromObject(json_current, "wifi_pass");
            if (cJSON_HasObjectItem(json_current, "wifi_iv"))
                cJSON_DeleteItemFromObject(json_current, "wifi_iv");
            if (cJSON_HasObjectItem(json_current, "wifi_pass_enc"))
                cJSON_DeleteItemFromObject(json_current, "wifi_pass_enc");

            // Adiciona novos
            cJSON_AddStringToObject(json_current, "wifi_iv", iv_hex);
            cJSON_AddStringToObject(json_current, "wifi_pass_enc", pass_hex);

            needs_restart = true;
            config_changed = true;
        }
    }
    // NOTA: Se new_pass for vazio, NÃO fazemos nada. Mantemos o "wifi_pass_enc"
    // que já estava no json_current.

    // --- C. Atualiza Outros Campos (Ex: Período) ---
    cJSON* new_period = cJSON_GetObjectItem(json_incoming, "sensor_period_s");
    if (cJSON_IsNumber(new_period)) {
        // Remove anterior e põe novo (mais fácil que replace para number)
        if (cJSON_HasObjectItem(json_current, "sensor_period_s"))
            cJSON_DeleteItemFromObject(json_current, "sensor_period_s");
        cJSON_AddNumberToObject(
            json_current, "sensor_period_s", new_period->valuedouble);
        config_changed = true;
    }

    // 4. Salvar no Disco (Apenas se houve mudança)
    if (config_changed || needs_restart) {
        char* final_json_str = cJSON_PrintUnformatted(json_current);
        sd_write_file_sync("/sdcard/www/config.json",
                           final_json_str,
                           strlen(final_json_str),
                           false,
                           pdMS_TO_TICKS(2000),
                           NULL);
        free(final_json_str);
    }

    // Limpeza
    cJSON_Delete(json_incoming);
    cJSON_Delete(json_current);

    // 5. Resposta ao Cliente
    if (needs_restart) {
        httpd_resp_send(
            req, "Config Saved (Restarting...)", HTTPD_RESP_USE_STRLEN);
        vTaskDelay(pdMS_TO_TICKS(500));
        esp_restart();
    } else {
        if (config_changed && config_task_handle != NULL) {
            xTaskNotifyGive(config_task_handle);  // Hot Reload
        }
        httpd_resp_send(req, "Saved (Hot Reload)", HTTPD_RESP_USE_STRLEN);
    }

    return ESP_OK;
}

/* ==========================================================================
   HANDLER DELETE: Limpo e com Auto-Reboot
   ========================================================================== */
static esp_err_t file_delete_handler(httpd_req_t* req) {
    char query_buf[512];
    char filepath_encoded[256];
    char filepath[256];

    // 1. Verificações de Input
    size_t query_len = httpd_req_get_url_query_len(req) + 1;
    
    if (query_len <= 1 || query_len > sizeof(query_buf)) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    if (httpd_req_get_url_query_str(req, query_buf, query_len) != ESP_OK) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    if (httpd_query_key_value(query_buf, "path", filepath_encoded, sizeof(filepath_encoded)) != ESP_OK) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    // 2. URL DECODE (Transformar %2F em /)
    int i = 0, j = 0;
    while (filepath_encoded[i] && j < sizeof(filepath) - 1) {
        if (filepath_encoded[i] == '%' && isxdigit((int)filepath_encoded[i+1]) && isxdigit((int)filepath_encoded[i+2])) {
            char hex[3] = { filepath_encoded[i+1], filepath_encoded[i+2], 0 };
            filepath[j++] = (char)strtol(hex, NULL, 16);
            i += 3;
        } else if (filepath_encoded[i] == '+') {
            filepath[j++] = ' ';
            i++;
        } else {
            filepath[j++] = filepath_encoded[i++];
        }
    }
    filepath[j] = '\0';

    // 3. Executar Delete
    sd_status_t status = sd_delete_file_sync(filepath);

    // 4. Verificar Sucesso (Apagado ou Já Inexistente)
    if (status == SD_STATUS_OK || status == SD_STATUS_ERR_FILE_NOT_FOUND) {
        
        ESP_LOGW(TAG, "Configuracao apagada ('%s'). Reiniciando sistema...", filepath);
        
        // Envia resposta ao browser antes de morrer
        httpd_resp_send(req, "Deleted. Rebooting...", HTTPD_RESP_USE_STRLEN);

        // Aguarda 1 segundo para garantir que a resposta HTTP sai da rede
        vTaskDelay(pdMS_TO_TICKS(1000));

        // Reinicia o ESP32
        esp_restart();
    } 
    
    // Erro real
    ESP_LOGE(TAG, "Falha ao apagar ficheiro. Status: %d", status);
    httpd_resp_send_500(req);
    return ESP_FAIL;
}
/* ==========================================================================
   SERVER INIT
   ========================================================================== */
httpd_handle_t start_webserver(void) {
    httpd_handle_t server = NULL;
    httpd_ssl_config_t config = HTTPD_SSL_CONFIG_DEFAULT();

    config.servercert = cacert_pem_start;
    config.servercert_len = cacert_pem_end - cacert_pem_start;
    config.prvtkey_pem = prvtkey_pem_start;
    config.prvtkey_len = prvtkey_pem_end - prvtkey_pem_start;
    config.httpd.stack_size = CONFIG_WEB_SERVER_STACK_SIZE;
    config.httpd.uri_match_fn = httpd_uri_match_wildcard;

    if (httpd_ssl_start(&server, &config) == ESP_OK) {
        httpd_uri_t system_uri = {.uri = "/api/system",
                                  .method = HTTP_GET,
                                  .handler = system_info_get_handler,
                                  .user_ctx = NULL};
        httpd_register_uri_handler(server, &system_uri);

        httpd_uri_t post_uri = {.uri = "/save",
                                .method = HTTP_POST,
                                .handler = data_post_handler,
                                .user_ctx = NULL};
        httpd_register_uri_handler(server, &post_uri);

        httpd_uri_t delete_uri = {
            .uri = "/api/delete",
            .method = HTTP_DELETE,
            .handler = file_delete_handler,
            .user_ctx = NULL
        };
        httpd_register_uri_handler(server, &delete_uri);

        httpd_uri_t get_uri = {.uri = "/*",
                               .method = HTTP_GET,
                               .handler = file_get_handler,
                               .user_ctx = NULL};
        httpd_register_uri_handler(server, &get_uri);

        ESP_LOGI(TAG, "HTTPS Server Started!");
        return server;
    }
    return NULL;
}

void stop_webserver(httpd_handle_t server) {
    if (server) httpd_stop(server);
}