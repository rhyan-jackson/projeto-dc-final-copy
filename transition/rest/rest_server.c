#include <string.h>
#include <stdio.h>

#include "rest_server.h"

#include "esp_http_server.h"
#include "esp_log.h"

static const char *TAG = "rest_server";

// Handle global do servidor HTTP
static httpd_handle_t s_httpd = NULL;

/* -------------------------------------------------------------------------- */
/*                     FUNÇÕES AUXILIARES PARA JSON / STATUS                  */
/* -------------------------------------------------------------------------- */

/**
 * @brief Constrói um JSON com o estado do sistema.
 *
 * Hoje: devolve valores de exemplo.
 * FUTURO: aqui é o lugar perfeito para:
 *   - ler última temperatura/umidade do DHT20
 *   - perguntar se o SD está montado
 *   - devolver info sobre MQTT (conectado ou não)
 */
static void build_status_json(char *buf, size_t buf_len)
{
    // Exemplos fictícios:
    float temp = 25.3f;      // TODO: ler do teu módulo DHT20
    float hum  = 60.1f;      // TODO: idem
    int   sd_ok = 1;         // TODO: perguntar ao sdservice se está ok
    int   mqtt_connected = 0; // TODO: perguntar ao módulo MQTT

    // IMPORTANTE: snprintf evita estouro do buffer
    snprintf(buf, buf_len,
             "{"
               "\"status\":\"ok\","
               "\"temp\":%.1f,"
               "\"hum\":%.1f,"
               "\"sd_ok\":%s,"
               "\"mqtt_connected\":%s"
             "}",
             temp,
             hum,
             sd_ok ? "true" : "false",
             mqtt_connected ? "true" : "false");
}

/* -------------------------------------------------------------------------- */
/*                            HANDLER: GET /api/status                        */
/* -------------------------------------------------------------------------- */

static esp_err_t status_get_handler(httpd_req_t *req)
{
    char resp[256]; // buffer pequeno, suficiente para JSON simples

    build_status_json(resp, sizeof(resp));

    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, resp, HTTPD_RESP_USE_STRLEN);

    return ESP_OK;
}

/* -------------------------------------------------------------------------- */
/*                            HANDLER: POST /api/config                       */
/* -------------------------------------------------------------------------- */

/**
 * @brief Exemplo de endpoint que recebe um JSON de configuração.
 *
 * Exemplo de JSON enviado pelo browser:
 *   {
 *     "logIntervalMs": 5000,
 *     "enableSdLogging": true
 *   }
 *
 * FUTURO:
 *   - aqui podes fazer parse "manual" desse JSON
 *   - atualizar variáveis globais do teu sistema
 *   - salvar config no NVS, etc.
 */
static esp_err_t config_post_handler(httpd_req_t *req)
{
    char buf[256];
    int total_len = req->content_len;
    int cur_len = 0;
    int received = 0;

    if (total_len >= (int)sizeof(buf)) {
        httpd_resp_send_err(req,
                            HTTPD_500_INTERNAL_SERVER_ERROR,
                            "Body too large");
        return ESP_FAIL;
    }

    // Lê o corpo da requisição inteira
    while (cur_len < total_len) {
        received = httpd_req_recv(req, buf + cur_len, total_len - cur_len);
        if (received <= 0) {
            httpd_resp_send_err(req,
                                HTTPD_500_INTERNAL_SERVER_ERROR,
                                "Failed to receive body");
            return ESP_FAIL;
        }
        cur_len += received;
    }

    buf[cur_len] = '\0';

    ESP_LOGI(TAG, "Config recebida: %s", buf);

    // FUTURO:
    //  - aqui podes fazer parse de JSON (mesmo "na mão", procurando por
    //    "logIntervalMs", "enableSdLogging", etc.)
    //  - atualizar variáveis do teu sistema

    const char *resp = "{\"result\":\"ok\"}";
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, resp, HTTPD_RESP_USE_STRLEN);

    return ESP_OK;
}

/* -------------------------------------------------------------------------- */
/*                           REGISTO DE ENDPOINTS                             */
/* -------------------------------------------------------------------------- */

/**
 * @brief Regista todos os endpoints REST que quiseres expor.
 *
 * FUTURO:
 *  - Para adicionar mais endpoints:
 *    1) cria um novo handler estático (ex: logs_get_handler)
 *    2) define um httpd_uri_t com o .uri e .method certos
 *    3) chama httpd_register_uri_handler(s_httpd, &novo_uri);
 */
static esp_err_t register_endpoints(httpd_handle_t server)
{
    // GET /api/status
    static const httpd_uri_t status_uri = {
        .uri       = "/api/status",
        .method    = HTTP_GET,
        .handler   = status_get_handler,
        .user_ctx  = NULL
    };

    // POST /api/config
    static const httpd_uri_t config_uri = {
        .uri       = "/api/config",
        .method    = HTTP_POST,
        .handler   = config_post_handler,
        .user_ctx  = NULL
    };

    esp_err_t ret;

    ret = httpd_register_uri_handler(server, &status_uri);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao registar /api/status (%s)", esp_err_to_name(ret));
        return ret;
    }

    ret = httpd_register_uri_handler(server, &config_uri);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao registar /api/config (%s)", esp_err_to_name(ret));
        return ret;
    }

    // FUTURO: exemplo de novo endpoint
    // static const httpd_uri_t logs_uri = {
    //     .uri      = "/api/logs",
    //     .method   = HTTP_GET,
    //     .handler  = logs_get_handler,
    //     .user_ctx = NULL
    // };
    // httpd_register_uri_handler(server, &logs_uri);

    return ESP_OK;
}

/* -------------------------------------------------------------------------- */
/*                           INÍCIO / FIM DO SERVIDOR                         */
/* -------------------------------------------------------------------------- */

esp_err_t rest_server_start(void)
{
    if (s_httpd != NULL) {
        ESP_LOGW(TAG, "Servidor REST já está a correr");
        return ESP_OK;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();

    // FUTURO:
    //  - Se quiseres servir caminhos com wildcard tipo "/api/file/*",
    //    podes ativar:
    //    config.uri_match_fn = httpd_uri_match_wildcard;
    //
    //  - Se precisares mudar a porta, usa:
    //    config.server_port = 8080; // exemplo

    esp_err_t ret = httpd_start(&s_httpd, &config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao iniciar HTTP server (%s)", esp_err_to_name(ret));
        s_httpd = NULL;
        return ret;
    }

    ret = register_endpoints(s_httpd);
    if (ret != ESP_OK) {
        httpd_stop(s_httpd);
        s_httpd = NULL;
        return ret;
    }

    ESP_LOGI(TAG, "Servidor REST iniciado na porta %d", config.server_port);
    return ESP_OK;
}

void rest_server_stop(void)
{
    if (s_httpd != NULL) {
        httpd_stop(s_httpd);
        s_httpd = NULL;
        ESP_LOGI(TAG, "Servidor REST parado");
    }
}
