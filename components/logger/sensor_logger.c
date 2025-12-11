#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cryptoservice.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led.h"
#include "logger.h"
#include "mqtt_service.h"
#include "sdservice.h"
#include "shared.h"

static const char* TAG = "logger";
#define SENSOR_LOG_PATH "/sdcard/sensor.log"
#define CSV_HEADER "Timestamp_ms,Temp_C,Hum_%,Period_s,Hmac"

static TaskHandle_t sensor_task_handle = NULL;
extern volatile global_data_t global_data;

/*
 * Checks if the log file has the correct CSV header.
 * If the file is missing or empty, it appends the header.
 */
static void check_and_write_header(void) {
    char read_buffer[64] = {0};
    sd_file_handle_t handle = NULL;
    size_t bytes_read = 0;
    size_t header_len = strlen(CSV_HEADER);

    // 1. Try opening file
    sd_status_t st = sd_open_read_sync(SENSOR_LOG_PATH, &handle);

    // Case A: New file -> Write Header
    if (st != SD_STATUS_OK) {
        ESP_LOGI(TAG, "New file detected. Writing CSV header.");
        sd_log_line_async(SENSOR_LOG_PATH, CSV_HEADER);
        return;
    }

    // Case B: Existing file -> Read first bytes
    st = sd_read_chunk_sync(handle, read_buffer, header_len, &bytes_read);
    sd_close_sync(handle);

    // 2. Validate Content
    if (st == SD_STATUS_OK && bytes_read >= header_len) {
        if (strncmp(read_buffer, CSV_HEADER, header_len) == 0) {
            ESP_LOGI(TAG, "Header OK.");
            return;
        }
    }

    // Case C: File exists but header is missing/wrong
    ESP_LOGW(TAG, "Header missing. Appending.");
    sd_log_line_async(SENSOR_LOG_PATH, CSV_HEADER);
}

static void sensor_logger_task(void* pvParameters) {
    // Buffer size increased to accommodate Data + 64 bytes HMAC Hex
    char log_buffer[256];
    char data_part[128];

    global_data_t local_snapshot;

    ESP_LOGI(TAG, "Logger Task Started. Target: %s", SENSOR_LOG_PATH);

    check_and_write_header();

    while (1) {
        // Wait for notification from Sensor Task (DHT20)
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        led_report_state(LED_STATE_NORMAL);

        // Snapshot global data to ensure consistency
        memcpy(&local_snapshot, (void*)&global_data, sizeof(global_data_t));
        int64_t time_ms = esp_timer_get_time() / 1000;

        // -------------------------------------------------------------
        // 1. SD Card Logging (Signed)
        // -------------------------------------------------------------

        // A. Format Payload
        int len = snprintf(data_part,
                           sizeof(data_part),
                           "%lld,%.2f,%.2f,%d",
                           time_ms,
                           local_snapshot.temperature,
                           local_snapshot.humidity,
                           local_snapshot.sensor_period_s);

        if (len > 0) {
            // B. Calculate HMAC-SHA256 using eFuse Key
            uint8_t mac[32];
            crypto_hmac_sha256((uint8_t*)data_part, len, mac);

            // C. Convert HMAC to Hex String
            char mac_hex[65];
            crypto_bytes_to_hex(mac, 32, mac_hex);

            // D. Combine Payload + HMAC
            snprintf(
                log_buffer, sizeof(log_buffer), "%s,%s", data_part, mac_hex);

            // E. Queue Write
            esp_err_t err = sd_log_line_async(SENSOR_LOG_PATH, log_buffer);

            if (err == ESP_OK) {
                led_report_state(LED_STATE_TRANSMISSION);  // Blink Yellow
                vTaskDelay(pdMS_TO_TICKS(2000));
                led_report_state(LED_STATE_NORMAL);
            } else {
                ESP_LOGW(TAG, "SD Log Failed: %s", esp_err_to_name(err));
            }
        }

        // -------------------------------------------------------------
        // 2. MQTT Logging
        // -------------------------------------------------------------
        esp_err_t err_mqtt = mqtt_log_sensor_data_async(
            local_snapshot.temperature, local_snapshot.humidity);

        if (err_mqtt != ESP_OK) {
            ESP_LOGW(TAG, "MQTT Failed: %s", esp_err_to_name(err_mqtt));
            led_report_state(LED_STATE_ERROR);
            vTaskDelay(pdMS_TO_TICKS(2000));
        }
    }
}

esp_err_t init_sensor_logger(void) {
    if (sensor_task_handle != NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    xTaskCreate(sensor_logger_task,
                "sensor_logger_task",
                4096,
                NULL,
                5,
                &sensor_task_handle);

    return ESP_OK;
}

void term_sensor_logger(void) {
    if (sensor_task_handle != NULL) {
        vTaskDelete(sensor_task_handle);
        sensor_task_handle = NULL;
    }
}

void sensor_logger_notify_event(void) {
    if (sensor_task_handle != NULL) {
        xTaskNotifyGive(sensor_task_handle);
    }
}