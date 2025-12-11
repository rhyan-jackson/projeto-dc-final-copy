#include "mqtt_service.h"

#include "esp_log.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "led.h"
#include "mqtt_client.h"
#include "shared.h"

static const char* TAG = "mqtt_svc";

/* ====== Internal Configuration ====== */
#define MQTT_SERVICE_QUEUE_LEN 16
#define MQTT_SERVICE_TASK_STACK 4096
#define MQTT_SERVICE_TASK_PRIO (tskIDLE_PRIORITY + 3)
#define MQTT_RETRY_INTERVAL_MS 5000

/* ====== Internal State ====== */
static QueueHandle_t s_mqtt_queue = NULL;
static esp_mqtt_client_handle_t s_mqtt_client = NULL;
static bool s_is_connected = false;

extern volatile global_data_t global_data;

/*
 * Background Task: Consumes the queue and publishes to MQTT.
 * Implements a "Store and Forward" logic with retry capability.
 */
static void mqtt_service_task(void* arg) {
    mqtt_request_t req;

    while (1) {
        // 1. Update Dashboard Stats
        // Allows the web interface to see if the queue is building up
        global_data.mqtt_queue_depth = uxQueueMessagesWaiting(s_mqtt_queue);

        // 2. Wait for Data
        // If connected, block indefinitely until data arrives.
        // If disconnected, timeout periodically to check connection status.
        TickType_t wait_ticks = s_is_connected
                                    ? portMAX_DELAY
                                    : pdMS_TO_TICKS(MQTT_RETRY_INTERVAL_MS);

        if (xQueueReceive(s_mqtt_queue, &req, wait_ticks) != pdTRUE) {
            continue;  // Queue empty or timeout
        }

        // 3. Attempt Publication
        if (s_is_connected && s_mqtt_client != NULL) {
            // Try to publish (QoS 1 ensures delivery confirmation at protocol
            // level)
            int msg_id = esp_mqtt_client_publish(
                s_mqtt_client, MQTT_SENSOR_TOPIC, req.payload, 0, 1, 0);

            // 4. Validate Submission
            // If msg_id < 0, the local TCP/IP stack rejected the request (e.g.,
            // buffer full)
            if (msg_id < 0) {
                // FAILURE CASE
                led_report_state(LED_STATE_ERROR);

                ESP_LOGW(TAG,
                         "Publish failed immediately (ID=%d). Forcing "
                         "disconnected state.",
                         msg_id);

                s_is_connected = false;

                // Update Global Stats
                global_data.mqtt_connected = false;
                global_data.mqtt_error_count++;

                // 5. Retry Logic (LIFO)
                // Push the message back to the front of the queue to prevent
                // data loss.
                if (xQueueSendToFront(s_mqtt_queue, &req, 0) != pdTRUE) {
                    ESP_LOGE(
                        TAG, "Queue full! Dropping message: %s", req.payload);
                }

                // Backoff delay to prevent tight error loops
                vTaskDelay(pdMS_TO_TICKS(1000));
            } else {
                // SUCCESS CASE
                led_report_state(LED_STATE_NORMAL);
                ESP_LOGI(
                    TAG, "Message published: %s (ID=%d)", req.payload, msg_id);

                global_data.mqtt_sent_count++;
            }
        } else {
            // DISCONNECTED CASE
            ESP_LOGW(TAG, "Disconnected. Buffering message...");

            global_data.mqtt_connected = false;

            // Push back to queue to try again later
            if (xQueueSendToFront(s_mqtt_queue, &req, 0) != pdTRUE) {
                ESP_LOGE(TAG, "Queue full! Dropping message: %s", req.payload);
                global_data.mqtt_error_count++;
            }
            vTaskDelay(pdMS_TO_TICKS(MQTT_RETRY_INTERVAL_MS));
        }
    }
}

/* =========================================================
 * API Implementation
 * ========================================================= */

esp_err_t mqtt_service_init(void* client) {
    if (s_mqtt_queue) return ESP_OK;  // Already initialized

    s_mqtt_client = (esp_mqtt_client_handle_t)client;

    if (!s_mqtt_client) {
        ESP_LOGE(TAG, "Invalid MQTT client handle!");
        return ESP_ERR_INVALID_ARG;
    }

    // 1. Create Data Queue
    s_mqtt_queue = xQueueCreate(MQTT_SERVICE_QUEUE_LEN, sizeof(mqtt_request_t));
    if (!s_mqtt_queue) {
        ESP_LOGE(TAG, "Failed to create MQTT queue");
        return ESP_ERR_NO_MEM;
    }

    // 2. Reset Statistics
    global_data.mqtt_connected = false;
    global_data.mqtt_sent_count = 0;
    global_data.mqtt_error_count = 0;
    global_data.mqtt_queue_depth = 0;

    // 3. Start Background Worker
    BaseType_t ok = xTaskCreate(mqtt_service_task,
                                "mqtt_svc_task",
                                MQTT_SERVICE_TASK_STACK,
                                NULL,
                                MQTT_SERVICE_TASK_PRIO,
                                NULL);

    if (ok != pdPASS) {
        vQueueDelete(s_mqtt_queue);
        s_mqtt_queue = NULL;
        ESP_LOGE(TAG, "Failed to create MQTT task");
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG,
             "MQTT Service initialized. Queue Size: %d.",
             MQTT_SERVICE_QUEUE_LEN);
    return ESP_OK;
}

void mqtt_service_set_connected(void) {
    s_is_connected = true;
    global_data.mqtt_connected = true;
    ESP_LOGI(TAG, "MQTT Service: Connected. Processing queue...");
}

void mqtt_service_set_disconnected(void) {
    s_is_connected = false;
    global_data.mqtt_connected = false;
    ESP_LOGW(TAG, "MQTT Service: Disconnected. Buffering messages...");
}

esp_err_t mqtt_log_sensor_data_async(float temperature, float humidity) {
    if (!s_mqtt_queue) return ESP_ERR_INVALID_STATE;

    mqtt_request_t req;

    // 1. Format JSON Payload
    snprintf(req.payload,
             sizeof(req.payload),
             "{\"temp\": %.1f, \"hum\": %.1f, \"status\": \"%s\"}",
             temperature,
             humidity,
             global_data.status_msg);

    // 2. Enqueue (Non-blocking)
    BaseType_t sent = xQueueSend(s_mqtt_queue, &req, 0);

    if (sent != pdTRUE) {
        ESP_LOGE(TAG, "MQTT Queue Full! Dropping message: %s", req.payload);
        global_data.mqtt_error_count++;
        return ESP_ERR_TIMEOUT;
    }

    return ESP_OK;
}