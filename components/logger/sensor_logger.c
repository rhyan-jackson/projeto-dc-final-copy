#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "logger.h"
#include "sdservice.h"
#include "shared.h"
#include "mqtt_service.h"
#include "led.h" // ADICIONADO: Necessário para controlo do LED

static const char* TAG = "logger";
#define SENSOR_LOG_PATH "/sdcard/sensor.log"
#define CSV_HEADER "Timestamp_ms,Temp_C,Hum_%,Period_s"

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
    char log_buffer[128];

    global_data_t local_snapshot;

    ESP_LOGI(TAG, "Task de Logger iniciada. Gravando em %s e enfileirando para MQTT.", SENSOR_LOG_PATH);
    sd_log_line_async(SENSOR_LOG_PATH, "Timestamp_ms,Temp_C,Hum_%,Period_s");

    check_and_write_header();

    while (1) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        // [LED] Início: Garante estado NORMAL (Verde) enquanto prepara dados
        led_report_state(LED_STATE_NORMAL);

        // Captura os dados globais atuais
        memcpy(&local_snapshot, (void*)&global_data, sizeof(global_data_t));
        int64_t time_ms = esp_timer_get_time() / 1000;
        
        // =================================================================
        // 1. Enfileirar para SD Card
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

            if (err == ESP_OK) {
                // [LED] SUCESSO SD: Pisca Amarelo (Transmissão) brevemente
                led_report_state(LED_STATE_TRANSMISSION);
                vTaskDelay(pdMS_TO_TICKS(2000)); // Delay para o flash ser visível
                led_report_state(LED_STATE_NORMAL);
            } else {
                // [LED] FALHA SD: Log interno, mas mantém VERDE (não alarma utilizador)
                ESP_LOGW(TAG, "Falha ao enfileirar log no SD: %s", esp_err_to_name(err));
            }
        }
        
        // =================================================================
        // 2. Enfileirar para MQTT Service
        // =================================================================
        // Envia os dados atuais de temperatura e umidade para o serviço MQTT de forma assíncrona
        esp_err_t err_mqtt = mqtt_log_sensor_data_async(local_snapshot.temperature, local_snapshot.humidity);
        bool has_mqtt_error = false;

        if (err_mqtt != ESP_OK) {
            ESP_LOGW(TAG, "Falha ao enfileirar dados MQTT: %s (fila cheia?)", esp_err_to_name(err_mqtt));
            has_mqtt_error = true;
        }

        // =================================================================
        // 3. Verificação de Erro Crítico (MQTT)
        // =================================================================
        if (has_mqtt_error) {
            // [LED] ERRO: Se falhar envio para rede, mostra VERMELHO por 2s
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