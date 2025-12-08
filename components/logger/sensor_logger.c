#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led.h"  // ADICIONADO: Necessário para controlo do LED
#include "logger.h"
#include "mqtt_service.h"
#include "sdservice.h"
#include "shared.h"
#include "cryptoservice.h"

static const char* TAG = "logger";
#define SENSOR_LOG_PATH "/sdcard/sensor.log"
#define CSV_HEADER "Timestamp_ms,Temp_C,Hum_%,Period_s,Hmac"

static TaskHandle_t sensor_task_handle = NULL;
extern volatile global_data_t global_data;

/* =========================================================
 * Helper: Verifica Cabeçalho CSV
 * ========================================================= */
static void check_and_write_header(void) {
    char read_buffer[64] = {0};
    sd_file_handle_t handle = NULL;
    size_t bytes_read = 0;
    size_t header_len = strlen(CSV_HEADER);

    // 1. Tenta abrir o arquivo para leitura (Síncrono)
    sd_status_t st = sd_open_read_sync(SENSOR_LOG_PATH, &handle);

    // CASO A: Arquivo não existe ou não monta -> Escreve cabeçalho novo
    if (st != SD_STATUS_OK) {
        ESP_LOGI(TAG, "Arquivo novo ou inexistente. Escrevendo cabeçalho.");
        sd_log_line_async(SENSOR_LOG_PATH, CSV_HEADER);
        return;
    }

    // CASO B: Arquivo existe -> Vamos ler o início
    // Lemos apenas o tamanho do cabeçalho para comparar
    st = sd_read_chunk_sync(handle, read_buffer, header_len, &bytes_read);

    // Importante: Fechar o arquivo antes de qualquer decisão de escrita
    sd_close_sync(handle);

    // 2. Verifica o conteúdo
    if (st == SD_STATUS_OK && bytes_read >= header_len) {
        // Compara o que lemos com o cabeçalho esperado
        if (strncmp(read_buffer, CSV_HEADER, header_len) == 0) {
            ESP_LOGI(TAG, "Cabecalho detectado. Nenhuma acao necessaria.");
            return;  // Já está lá, sai da função
        }
    }

    // CASO C: O arquivo existe mas está vazio ou tem dados diferentes no topo
    // (Nota: Como é FAT, não conseguimos inserir no topo, fazemos append)
    ESP_LOGW(TAG, "Cabecalho ausente no arquivo existente. Adicionando.");
    sd_log_line_async(SENSOR_LOG_PATH, CSV_HEADER);
}

static void sensor_logger_task(void* pvParameters) {
    // Aumentei o buffer para 256 bytes para caber os dados + 64 bytes de Hex
    // HMAC
    char log_buffer[256];
    char data_part[128];  // Buffer temporário para os dados puros

    global_data_t local_snapshot;

    ESP_LOGI(TAG,
             "Task de Logger iniciada. Gravando em %s (COM ASSINATURA).",
             SENSOR_LOG_PATH);

    // Nota: Se o arquivo já existir com cabeçalho antigo, o novo append
    // vai misturar formatos. Idealmente, apague o log antigo do SD.
    check_and_write_header();

    while (1) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        led_report_state(LED_STATE_NORMAL);

        memcpy(&local_snapshot, (void*)&global_data, sizeof(global_data_t));
        int64_t time_ms = esp_timer_get_time() / 1000;

        // =================================================================
        // 1. Preparar Dados e Assinar (HMAC)
        // =================================================================

        // A. Formata apenas os dados (payload)
        int len = snprintf(data_part,
                           sizeof(data_part),
                           "%lld,%.2f,%.2f,%d",
                           time_ms,
                           local_snapshot.temperature,
                           local_snapshot.humidity,
                           local_snapshot.sensor_period_s);

        if (len > 0) {
            // B. Calcula o HMAC desses dados usando a chave do eFuse
            uint8_t mac[32];  // SHA-256 produz 32 bytes
            crypto_hmac_sha256((uint8_t*)data_part, len, mac);

            // C. Converte para Hexadecimal (string legível)
            char mac_hex[65];  // 32 bytes * 2 chars + null terminator
            crypto_bytes_to_hex(mac, 32, mac_hex);

            // D. Monta a linha final: DADOS + VÍRGULA + HMAC
            snprintf(
                log_buffer, sizeof(log_buffer), "%s,%s", data_part, mac_hex);

            // Envia para o SD
            esp_err_t err = sd_log_line_async(SENSOR_LOG_PATH, log_buffer);

            if (err == ESP_OK) {
                led_report_state(LED_STATE_TRANSMISSION);
                vTaskDelay(pdMS_TO_TICKS(2000));  // Flash rápido
                led_report_state(LED_STATE_NORMAL);
            } else {
                ESP_LOGW(TAG, "Falha SD: %s", esp_err_to_name(err));
            }
        }

        // =================================================================
        // 2. MQTT (Mantém-se igual - envia apenas dados úteis)
        // =================================================================
        esp_err_t err_mqtt = mqtt_log_sensor_data_async(
            local_snapshot.temperature, local_snapshot.humidity);

        if (err_mqtt != ESP_OK) {
            ESP_LOGW(TAG, "Falha MQTT: %s", esp_err_to_name(err_mqtt));
            led_report_state(LED_STATE_ERROR);
            vTaskDelay(pdMS_TO_TICKS(2000));
        }
    }
}

esp_err_t init_sensor_logger(void) {
    // Verify if the sensor_logger_task is already running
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
    if (sensor_task_handle == NULL) {
        ESP_LOGW(TAG,
                 "Sensor logger were already NULL before terminate function, "
                 "exited without errors.");
    }
    vTaskDelete(sensor_task_handle);
    sensor_task_handle = NULL;
}

void sensor_logger_notify_event(void) {
    if (sensor_task_handle != NULL) {
        xTaskNotifyGive(sensor_task_handle);
    }
}