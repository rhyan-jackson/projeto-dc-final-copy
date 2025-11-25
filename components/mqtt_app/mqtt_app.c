#include <stdio.h>
#include <string.h>
#include "esp_system.h"
#include "esp_log.h"
#include "mqtt_client.h"
#include "esp_tls.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "mqtt_app.h"
#include "shared.h"

static const char *TAG = "mqtt_app";

// REFERÊNCIAS AO CERTIFICADO "server_cert.pem"
// O Linker substitui pontos por underscores e adiciona _binary_ ... _start
extern const uint8_t server_cert_pem_start[] asm("_binary_server_cert_pem_start");
extern const uint8_t server_cert_pem_end[]   asm("_binary_server_cert_pem_end");

extern volatile global_data_t global_data;

// Task que envia os dados para a nuvem periodicamente
static void mqtt_publish_task(void *pvParameters)
{
    esp_mqtt_client_handle_t client = (esp_mqtt_client_handle_t)pvParameters;
    char payload[128];

    while (1) {
        // Formata JSON com os dados globais atuais
        snprintf(payload, sizeof(payload), 
                 "{\"temp\": %.1f, \"hum\": %.1f, \"status\": \"%s\"}", 
                 global_data.temperature, 
                 global_data.humidity,
                 global_data.status_msg);

        // Publica (QoS 1 para garantir entrega)
        int msg_id = esp_mqtt_client_publish(client, "/topic/sensor_data", payload, 0, 1, 0);
        ESP_LOGI(TAG, "Dados publicados: %s (ID=%d)", payload, msg_id);

        vTaskDelay(pdMS_TO_TICKS(global_data.sensor_period_s * 1000));
    }
}

static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data)
{
    esp_mqtt_event_handle_t event = event_data;
    esp_mqtt_client_handle_t client = event->client;
    static TaskHandle_t xPublishTask = NULL;

    switch ((esp_mqtt_event_id_t)event_id) {
    case MQTT_EVENT_CONNECTED:
        ESP_LOGI(TAG, "MQTT Conectado!");
        // Cria a task de publicação apenas quando conectar
        if (xPublishTask == NULL) {
            xTaskCreate(mqtt_publish_task, "mqtt_pub", 4096, (void*)client, 5, &xPublishTask);
        }
        break;

    case MQTT_EVENT_DISCONNECTED:
        ESP_LOGW(TAG, "MQTT Desconectado");
        // Remove a task se desconectar
        if (xPublishTask != NULL) {
            vTaskDelete(xPublishTask);
            xPublishTask = NULL;
        }
        break;

    case MQTT_EVENT_ERROR:
        ESP_LOGE(TAG, "Erro MQTT");
        if (event->error_handle->error_type == MQTT_ERROR_TYPE_TCP_TRANSPORT) {
            ESP_LOGE(TAG, "Erro Transport: %s", strerror(event->error_handle->esp_transport_sock_errno));
        }
        break;
    
    default:
        break;
    }
}

esp_err_t mqtt_app_start(void)
{
    const esp_mqtt_client_config_t mqtt_cfg = {
        .broker = {
            .address.uri = CONFIG_BROKER_URI,
            .verification.certificate = (const char *)server_cert_pem_start
        },
    };

    // 1. Inicializar o cliente
    esp_mqtt_client_handle_t client = esp_mqtt_client_init(&mqtt_cfg);
    if (client == NULL) {
        ESP_LOGE(TAG, "Falha ao criar cliente MQTT (falta de memoria?)");
        return ESP_ERR_NO_MEM; // Ou ESP_FAIL
    }

    // 2. Registar eventos
    esp_err_t err = esp_mqtt_client_register_event(client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao registar eventos MQTT: %s", esp_err_to_name(err));
        return err;
    }

    // 3. Iniciar o cliente
    err = esp_mqtt_client_start(client);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao iniciar MQTT: %s", esp_err_to_name(err));
        return err;
    }

    return ESP_OK;
}