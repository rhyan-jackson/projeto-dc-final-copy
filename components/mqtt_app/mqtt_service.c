#include "mqtt_service.h"
#include "mqtt_client.h"       
#include "freertos/queue.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "shared.h" 
#include "led.h"

static const char *TAG = "mqtt_svc";

/* ====== Configuração Interna ====== */
#define MQTT_SERVICE_QUEUE_LEN 16
#define MQTT_SERVICE_TASK_STACK 4096
#define MQTT_SERVICE_TASK_PRIO  (tskIDLE_PRIORITY + 3)
#define MQTT_RETRY_INTERVAL_MS  5000 

/* ====== Estado Interno ====== */
static QueueHandle_t            s_mqtt_queue = NULL;
static esp_mqtt_client_handle_t s_mqtt_client = NULL;
static bool                     s_is_connected = false;

extern volatile global_data_t global_data;

/* =========================================================
 * Task de Serviço MQTT
 * ========================================================= */
static void mqtt_service_task(void *arg)
{
    mqtt_request_t req;

    while (1) {
        // [DASHBOARD] Atualiza a profundidade da fila para o site ver
        global_data.mqtt_queue_depth = uxQueueMessagesWaiting(s_mqtt_queue);

        // Espera por pedido na fila ou timeout se desconectado
        TickType_t wait_ticks = s_is_connected ? portMAX_DELAY : pdMS_TO_TICKS(MQTT_RETRY_INTERVAL_MS);

        if (xQueueReceive(s_mqtt_queue, &req, wait_ticks) != pdTRUE) {
            // Fila vazia ou timeout expirou
            continue;
        }

        if (s_is_connected && s_mqtt_client != NULL) {
            // Tenta publicar (QoS 1)
            int msg_id = esp_mqtt_client_publish(s_mqtt_client, MQTT_SENSOR_TOPIC, req.payload, 0, 1, 0);

            // Verifica se a publicação foi aceita pelo stack TCP/IP do ESP
            if (msg_id < 0) {
                // ERRO
                led_report_state(LED_STATE_ERROR);
                
                ESP_LOGW(TAG, "Falha imediata no publish (ID=%d). Forçando status desconectado.", msg_id);
                
                s_is_connected = false; 
                
                // [DASHBOARD] Atualiza stats
                global_data.mqtt_connected = false;
                global_data.mqtt_error_count++;

                // LÓGICA ORIGINAL: Devolve a mensagem para o topo da fila para não perder dados
                if (xQueueSendToFront(s_mqtt_queue, &req, 0) != pdTRUE) {
                    ESP_LOGE(TAG, "Fila cheia! Mensagem perdida: %s", req.payload);
                }
                
                // Pequeno delay para evitar loop rápido se houver falha contínua
                vTaskDelay(pdMS_TO_TICKS(1000));
            } 
            else {
                // SUCESSO
                led_report_state(LED_STATE_NORMAL);
                ESP_LOGI(TAG, "Mensagem publicada: %s (ID=%d)", req.payload, msg_id);
                
                // [DASHBOARD] Incrementa contador
                global_data.mqtt_sent_count++;
            }
        } else {
            // DESCONECTADO
            ESP_LOGW(TAG, "Desconectado. Aguardando conexão para publicar...");
            
            // [DASHBOARD]
            global_data.mqtt_connected = false;

            // LÓGICA ORIGINAL: Devolve para topo da fila
            if (xQueueSendToFront(s_mqtt_queue, &req, 0) != pdTRUE) {
                ESP_LOGE(TAG, "Fila cheia! Mensagem perdida: %s", req.payload);
                global_data.mqtt_error_count++; // Conta como erro se perdermos a msg
            }
            vTaskDelay(pdMS_TO_TICKS(MQTT_RETRY_INTERVAL_MS));
        }
    }
}

/* =========================================================
 * API
 * ========================================================= */
esp_err_t mqtt_service_init(void *client)
{
    if (s_mqtt_queue) return ESP_OK;

    s_mqtt_client = (esp_mqtt_client_handle_t)client;

    if (!s_mqtt_client) {
        ESP_LOGE(TAG, "Cliente MQTT inválido!");
        return ESP_ERR_INVALID_ARG;
    }

    s_mqtt_queue = xQueueCreate(MQTT_SERVICE_QUEUE_LEN, sizeof(mqtt_request_t));
    if (!s_mqtt_queue) {
        ESP_LOGE(TAG, "Falha ao criar fila MQTT");
        return ESP_ERR_NO_MEM;
    }

    // Reset de contadores globais
    global_data.mqtt_connected = false;
    global_data.mqtt_sent_count = 0;
    global_data.mqtt_error_count = 0;
    global_data.mqtt_queue_depth = 0;

    BaseType_t ok = xTaskCreate(
        mqtt_service_task,
        "mqtt_svc_task",
        MQTT_SERVICE_TASK_STACK,
        NULL,
        MQTT_SERVICE_TASK_PRIO,
        NULL
    );

    if (ok != pdPASS) {
        vQueueDelete(s_mqtt_queue);
        s_mqtt_queue = NULL;
        ESP_LOGE(TAG, "Falha ao criar task MQTT");
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "Serviço MQTT inicializado. Fila de %d elementos.", MQTT_SERVICE_QUEUE_LEN);
    return ESP_OK;
}

void mqtt_service_set_connected(void)
{
    s_is_connected = true;
    global_data.mqtt_connected = true;
    ESP_LOGI(TAG, "Serviço MQTT: Conectado. Processando fila...");
}

void mqtt_service_set_disconnected(void)
{
    s_is_connected = false;
    global_data.mqtt_connected = false;
    ESP_LOGW(TAG, "Serviço MQTT: Desconectado. Mensagens serão enfileiradas...");
}

esp_err_t mqtt_log_sensor_data_async(float temperature, float humidity)
{
    if (!s_mqtt_queue) return ESP_ERR_INVALID_STATE;

    mqtt_request_t req;

    // Formata JSON
    snprintf(req.payload, sizeof(req.payload),
             "{\"temp\": %.1f, \"hum\": %.1f, \"status\": \"%s\"}",
             temperature,
             humidity,
             global_data.status_msg);

    // Envia para fila (não bloqueante)
    BaseType_t sent = xQueueSend(s_mqtt_queue, &req, 0);

    if (sent != pdTRUE) {
        ESP_LOGE(TAG, "Fila MQTT cheia! Mensagem perdida: %s", req.payload);
        global_data.mqtt_error_count++; // Conta erro de overflow
        return ESP_ERR_TIMEOUT;
    }

    return ESP_OK;
}