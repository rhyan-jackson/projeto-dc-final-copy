#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "logger.h"
#include "shared.h"
#include "sdservice.h"
#include "mqtt_service.h" // NOVO: Incluir o serviço MQTT

static const char *TAG = "logger";
#define SENSOR_LOG_PATH "/sdcard/sensor.log"

static TaskHandle_t sensor_task_handle = NULL;
extern volatile global_data_t global_data;

static void sensor_logger_task(void *pvParameters) {
    char log_buffer[128];
    
    global_data_t local_snapshot;

    ESP_LOGI(TAG, "Task de Logger iniciada. Gravando em %s e enfileirando para MQTT.", SENSOR_LOG_PATH);
    sd_log_line_async(SENSOR_LOG_PATH, "Timestamp_ms,Temp_C,Hum_%,Period_s");

    while(1) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        // Captura os dados globais atuais
        memcpy(&local_snapshot, (void*)&global_data, sizeof(global_data_t));
        int64_t time_ms = esp_timer_get_time() / 1000;

        // =================================================================
        // 1. Enfileirar para SD Card (mantido)
        // =================================================================
        // Formato SD: Timestamp, Temperatura, Umidade, Período
        int len = snprintf(log_buffer, sizeof(log_buffer), "%lld,%.2f,%.2f,%d",
                           time_ms,
                           local_snapshot.temperature,
                           local_snapshot.humidity,
                           local_snapshot.sensor_period_s);

        // Verifica se a formatação funcionou
        if (len > 0 && len < sizeof(log_buffer)) {
            esp_err_t err = sd_log_line_async(SENSOR_LOG_PATH, log_buffer);
            
            if (err != ESP_OK) {
                ESP_LOGW(TAG, "Falha ao enfileirar log no SD: %s", esp_err_to_name(err));
            }
        }
        
        // =================================================================
        // 2. Enfileirar para MQTT Service (NOVO)
        // =================================================================
        // Envia os dados atuais de temperatura e umidade para o serviço MQTT de forma assíncrona
        esp_err_t err_mqtt = mqtt_log_sensor_data_async(local_snapshot.temperature, local_snapshot.humidity);

        if (err_mqtt != ESP_OK) {
            ESP_LOGW(TAG, "Falha ao enfileirar dados MQTT: %s (fila cheia?)", esp_err_to_name(err_mqtt));
        }
        // Os dados de status (ex: "Erro Sensor") são obtidos pelo mqtt_service usando global_data.status_msg

    }
}

esp_err_t init_sensor_logger(void) {

    // Verify if the sensor_logger_task is already running
    if (sensor_task_handle != NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    xTaskCreate(sensor_logger_task, "sensor_logger_task", 4096, NULL, 5, &sensor_task_handle);

    return ESP_OK;

}

void term_sensor_logger(void) {
    if (sensor_task_handle == NULL) {
        ESP_LOGW(TAG, "Sensor logger were already NULL before terminate function, exited without errors.");
    }
    vTaskDelete(sensor_task_handle);
    sensor_task_handle = NULL;
}

void sensor_logger_notify_event(void) {
    if (sensor_task_handle != NULL) {
        xTaskNotifyGive(sensor_task_handle);
    }
}