#include "webservice.h"

#include <stdlib.h>
#include <sys/param.h>

#include "cJSON.h"
#include "esp_chip_info.h"
#include "esp_https_server.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "sdkconfig.h"
#include "sdservice.h"
#include "shared.h"

static const char* TAG = "webserver";

#ifndef CONFIG_WEB_SERVER_STACK_SIZE
#define CONFIG_WEB_SERVER_STACK_SIZE 8192
#endif

#ifndef CONFIG_WEB_SERVER_MAX_UPLOAD_SIZE
#define CONFIG_WEB_SERVER_MAX_UPLOAD_SIZE 4096
#endif

#define SCRATCH_BUFSIZE 2048

extern const unsigned char cacert_pem_start[] asm("_binary_cacert_pem_start");
extern const unsigned char cacert_pem_end[] asm("_binary_cacert_pem_end");
extern const unsigned char prvtkey_pem_start[] asm("_binary_prvtkey_pem_start");
extern const unsigned char prvtkey_pem_end[] asm("_binary_prvtkey_pem_end");

extern volatile global_data_t global_data;
extern volatile TaskHandle_t config_task_handle;

/* ==========================================================================
   HANDLER API: Informações do Sistema em Tempo Real (JSON)
   ========================================================================== */
static esp_err_t system_info_get_handler(httpd_req_t* req) {
    // 1. Coleta dados do sistema
    esp_chip_info_t chip_info;
    esp_chip_info(&chip_info);

    // 2. Cria o objeto JSON
    cJSON* root = cJSON_CreateObject();

    // Uptime em segundos (esp_timer_get_time retorna microsegundos)
    uint32_t uptime_sec = esp_timer_get_time() / 1000000;
    uint32_t free_heap = esp_get_free_heap_size();
    uint32_t total_heap = heap_caps_get_total_size(MALLOC_CAP_DEFAULT);
    uint32_t used_heap = total_heap - free_heap;

    // Adiciona os campos
    cJSON_AddNumberToObject(root, "uptime", uptime_sec);
    cJSON_AddStringToObject(
        root, "model", "ESP32-C6");  // Pode ser dinâmico se quiser
    cJSON_AddNumberToObject(root, "total_heap", total_heap);
    cJSON_AddNumberToObject(root, "used_heap", used_heap);
    // TODO: Adicionar aqui as variáveis que estarão sendo escritas na main
    cJSON_AddNumberToObject(root, "temperatura", global_data.temperature);
    cJSON_AddNumberToObject(root, "humidade", global_data.humidity);
    cJSON_AddStringToObject(root, "status_msg", (char*)global_data.status_msg);

    // 3. Converte para string JSON
    const char* json_response = cJSON_PrintUnformatted(root);

    // 4. Envia a resposta
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, json_response, strlen(json_response));

    // 5. Limpeza (Fundamental para não vazar memória)
    free((void*)json_response);
    cJSON_Delete(root);

    return ESP_OK;
}

/* ==========================================================================
   HANDLER GET: Arquivos Estáticos (SD) com Fallback
   ========================================================================== */
static esp_err_t file_get_handler(httpd_req_t* req) {
    char filepath[CONFIG_HTTPD_MAX_URI_LEN + 32];
    bool is_config_request = false;

    // 1. Definição do Caminho
    if (strcmp(req->uri, "/") == 0) {
        snprintf(filepath, sizeof(filepath), "/sdcard/www/index.html");
    } else if (strcmp(req->uri, "/config.json") == 0) {
        snprintf(filepath, sizeof(filepath), "/sdcard/www/config.json");
        is_config_request = true;
    } else {
        snprintf(filepath, sizeof(filepath), "/sdcard/www%s", req->uri);
    }

    // 2. Tenta abrir o arquivo
    sd_file_handle_t file_handle;
    sd_status_t status = sd_open_read_sync(filepath, &file_handle);

    // Fallback para config default
    if (status != SD_STATUS_OK && is_config_request) {
        ESP_LOGW(TAG, "Config usuario missing. Usando DEFAULT.");
        snprintf(filepath, sizeof(filepath), "/sdcard/default_config.json");
        status = sd_open_read_sync(filepath, &file_handle);
    }

    if (status != SD_STATUS_OK) {
        httpd_resp_send_404(req);
        return ESP_FAIL;
    }

    /* ==========================================================
       Definir o Content-Type baseado na extensão
       ========================================================== */
    const char* type = "text/plain";  // Default
    if (strstr(filepath, ".html")) {
        type = "text/html";
    } else if (strstr(filepath, ".css")) {
        type = "text/css";
    } else if (strstr(filepath, ".js")) {
        type = "application/javascript";
    } else if (strstr(filepath, ".json")) {
        type = "application/json";
    } else if (strstr(filepath, ".png")) {
        type = "image/png";
    } else if (strstr(filepath, ".ico")) {
        type = "image/x-icon";
    }

    httpd_resp_set_type(req, type);
    /* ========================================================== */

    // 3. Aloca buffer para leitura
    char* chunk = malloc(SCRATCH_BUFSIZE);
    if (!chunk) {
        sd_close_sync(file_handle);
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    // 4. Envia o arquivo em chunks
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
    httpd_resp_send_chunk(req, NULL, 0);  // Finaliza a resposta
    return ESP_OK;
}

/* ==========================================================================
   HANDLER POST: Salvar Config
   ========================================================================== */
static esp_err_t data_post_handler(httpd_req_t* req) {
    if (req->content_len > CONFIG_WEB_SERVER_MAX_UPLOAD_SIZE) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    char* buf = malloc(req->content_len + 1);
    if (!buf) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    int ret = httpd_req_recv(req, buf, req->content_len);
    if (ret <= 0) {
        free(buf);
        return ESP_FAIL;
    }
    buf[ret] = '\0';

    sd_response_t resp;
    sd_status_t st = sd_write_file_sync(
        "/sdcard/www/config.json", buf, ret, false, pdMS_TO_TICKS(2000), &resp);

    if (config_task_handle != NULL) {
        xTaskNotifyGive(config_task_handle);
        ESP_LOGI(TAG, "Notificacao enviada para recarregar configs.");
    }

    free(buf);

    if (st == SD_STATUS_OK) {
        httpd_resp_send(req, "Salvo com sucesso", HTTPD_RESP_USE_STRLEN);
        esp_restart();
        return ESP_OK;
    } else {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }
}

httpd_handle_t start_webserver(void) {
    httpd_handle_t server = NULL;
    ESP_LOGI(TAG, "Iniciando Servidor HTTPS (Embedded Certs)...");

    // Configuration HTTPS
    httpd_ssl_config_t config = HTTPD_SSL_CONFIG_DEFAULT();

    ESP_LOGI(TAG, "Debug Certs:");
    ESP_LOGI(TAG, "CACERT Start Address: %p", cacert_pem_start);
    ESP_LOGI(TAG, "CACERT Size: %d", cacert_pem_end - cacert_pem_start);
    ESP_LOGI(TAG, "KEY Start Address: %p", prvtkey_pem_start);

    // Point to the memory address of the embed certificates
    config.servercert = cacert_pem_start;
    config.servercert_len = cacert_pem_end - cacert_pem_start;

    config.prvtkey_pem = prvtkey_pem_start;
    config.prvtkey_len = prvtkey_pem_end - prvtkey_pem_start;

    config.httpd.stack_size = CONFIG_WEB_SERVER_STACK_SIZE;
    config.httpd.uri_match_fn = httpd_uri_match_wildcard;

    if (httpd_ssl_start(&server, &config) == ESP_OK) {
        // 1. Rota API Sistema (Prioridade)
        httpd_uri_t system_uri = {.uri = "/api/system",
                                  .method = HTTP_GET,
                                  .handler = system_info_get_handler,
                                  .user_ctx = NULL};
        httpd_register_uri_handler(server, &system_uri);

        // 2. Rota POST Save
        httpd_uri_t post_uri = {.uri = "/save",
                                .method = HTTP_POST,
                                .handler = data_post_handler,
                                .user_ctx = NULL};
        httpd_register_uri_handler(server, &post_uri);

        // 3. Rota Arquivos (Wildcard - Última)
        httpd_uri_t get_uri = {.uri = "/*",
                               .method = HTTP_GET,
                               .handler = file_get_handler,
                               .user_ctx = NULL};
        httpd_register_uri_handler(server, &get_uri);

        ESP_LOGI(TAG, "HTTPS Server iniciado com sucesso!");
        return server;
    }

    ESP_LOGE(TAG, "Falha ao iniciar HTTPS Server!");
    return NULL;
}

void stop_webserver(httpd_handle_t server) {
    if (server) httpd_stop(server);
}