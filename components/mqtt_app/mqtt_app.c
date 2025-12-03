// mqtt_app.c (MODIFICADO)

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
#include "mqtt_service.h" // NOVO: Incluir o serviço
#include "led.h"

static const char *TAG = "mqtt_app";

// REFERÊNCIAS AO CERTIFICADO "server_cert.pem"
extern const uint8_t server_cert_pem_start[] asm("_binary_server_cert_pem_start");
extern const uint8_t server_cert_pem_end[]   asm("_binary_server_cert_pem_end");

extern volatile global_data_t global_data;

// TAREFA DE PUBLICAÇÃO PERIÓDICA REMOVIDA

static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data)
{
    esp_mqtt_event_handle_t event = event_data;

    switch ((esp_mqtt_event_id_t)event_id) {
    case MQTT_EVENT_CONNECTED:
        ESP_LOGI(TAG, "MQTT Conectado! Notificando serviço...");
        // Notifica o serviço que ele pode começar a publicar
        mqtt_service_set_connected(); 
        break;

    case MQTT_EVENT_DISCONNECTED:
        ESP_LOGW(TAG, "MQTT Desconectado! Notificando serviço...");
        // Notifica o serviço para parar de tentar publicar e apenas enfileirar
        mqtt_service_set_disconnected();
        led_report_state(LED_STATE_ERROR);
        break;

    case MQTT_EVENT_ERROR:
        ESP_LOGE(TAG, "Erro MQTT");
        if (event->error_handle->error_type == MQTT_ERROR_TYPE_TCP_TRANSPORT) {
            ESP_LOGE(TAG, "Erro Transport: %s", strerror(event->error_handle->esp_transport_sock_errno));
        }
        led_report_state(LED_STATE_ERROR);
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
        .session = {
            .keepalive = 5,
        },
    };

    // 1. Inicializar o cliente
    esp_mqtt_client_handle_t client = esp_mqtt_client_init(&mqtt_cfg);
    if (client == NULL) {
        ESP_LOGE(TAG, "Falha ao criar cliente MQTT (falta de memoria?)");
        return ESP_ERR_NO_MEM; // Ou ESP_FAIL
    }
    
    // 2. Inicializar o Serviço
    // O serviço precisa do handle do cliente para publicar
    esp_err_t err = mqtt_service_init(client);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao inicializar serviço MQTT: %s", esp_err_to_name(err));
        return err;
    }

    // 3. Registar eventos
    err = esp_mqtt_client_register_event(client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao registar eventos MQTT: %s", esp_err_to_name(err));
        return err;
    }

    // 4. Iniciar o cliente (começa a tentar conectar)
    err = esp_mqtt_client_start(client);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao iniciar MQTT: %s", esp_err_to_name(err));
        return err;
    }

    return ESP_OK;
}