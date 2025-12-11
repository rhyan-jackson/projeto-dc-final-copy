#include "mqtt_app.h"

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_system.h"
#include "esp_tls.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led.h"
#include "mqtt_client.h"
#include "mqtt_service.h"
#include "shared.h"

static const char* TAG = "mqtt_app";

// Embedded Certificate References (from CMake)
extern const uint8_t server_cert_pem_start[] asm(
    "_binary_server_cert_pem_start");
extern const uint8_t server_cert_pem_end[] asm("_binary_server_cert_pem_end");

extern volatile global_data_t global_data;

/*
 * MQTT Event Handler.
 * Bridges the low-level MQTT client events with our high-level Service logic.
 */
static void mqtt_event_handler(void* handler_args,
                               esp_event_base_t base,
                               int32_t event_id,
                               void* event_data) {
    esp_mqtt_event_handle_t event = event_data;

    switch ((esp_mqtt_event_id_t)event_id) {
        case MQTT_EVENT_CONNECTED:
            ESP_LOGI(TAG, "MQTT Connected. Signaling Service...");
            // Notify service to start draining the queue
            mqtt_service_set_connected();
            break;

        case MQTT_EVENT_DISCONNECTED:
            ESP_LOGW(TAG, "MQTT Disconnected. Signaling Service...");
            // Notify service to pause queue processing
            mqtt_service_set_disconnected();
            led_report_state(LED_STATE_ERROR);
            break;

        case MQTT_EVENT_ERROR:
            ESP_LOGE(TAG, "MQTT Protocol Error");
            if (event->error_handle->error_type ==
                MQTT_ERROR_TYPE_TCP_TRANSPORT) {
                ESP_LOGE(
                    TAG,
                    "Transport Error: %s",
                    strerror(event->error_handle->esp_transport_sock_errno));
            }
            led_report_state(LED_STATE_ERROR);
            break;

        default:
            break;
    }
}

esp_err_t mqtt_app_start(void) {
    // 1. Configure Client with SSL/TLS
    const esp_mqtt_client_config_t mqtt_cfg = {
        .broker = {.address.uri = CONFIG_BROKER_URI,
                   .verification.certificate =
                       (const char*)server_cert_pem_start},
        .session =
            {
                .keepalive = 5,
            },
    };

    // 2. Create Client Handle
    esp_mqtt_client_handle_t client = esp_mqtt_client_init(&mqtt_cfg);
    if (client == NULL) {
        ESP_LOGE(TAG, "Failed to create MQTT client (OOM?)");
        return ESP_ERR_NO_MEM;
    }

    // 3. Initialize the Queue Service
    // The service requires the client handle to perform publications
    esp_err_t err = mqtt_service_init(client);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to init MQTT Service: %s", esp_err_to_name(err));
        return err;
    }

    // 4. Register Event Callbacks
    err = esp_mqtt_client_register_event(
        client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register callback: %s", esp_err_to_name(err));
        return err;
    }

    // 5. Start the Client (Begins connection attempts)
    err = esp_mqtt_client_start(client);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start MQTT client: %s", esp_err_to_name(err));
        return err;
    }

    return ESP_OK;
}