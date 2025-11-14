// main.c — exemplo mínimo usando sdservice (sem sdcard.h)

#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

#include "cJSON.h"
#include "sdservice.h"
#include "led.h"

#define LOG_PATH "/sdcard/app.log"
#define CONFIG_PATH "/sdcard/config.json"

static const char *TAG = "MAIN";

volatile uint32_t sensor_read_period_s = 1;

static const char* sd_status_str(sd_status_t s) {
    switch (s) {
        case SD_STATUS_OK:              return "OK";
        case SD_STATUS_ERR_NOT_MOUNTED: return "NOT_MOUNTED";
        case SD_STATUS_ERR_IO:          return "IO";
        case SD_STATUS_ERR_TIMEOUT:     return "TIMEOUT";
        case SD_STATUS_ERR_INVALID_ARG: return "INVALID_ARG";
        case SD_STATUS_ERR_BUSY:        return "BUSY";
        case SD_STATUS_ERR_NO_SPACE:    return "NO_SPACE";
        case SD_STATUS_ERR_INTERNAL:    return "INTERNAL";
        case SD_STATUS_ERR_PARSE_JSON:  return "PARSE_JSON";
        default:                        return "UNKNOWN";
    }
}

void app_main(void)
{
    /* Inicializa o serviço SD (task + fila + montagem do cartão) */
    if (sd_service_init() != ESP_OK) {
        ESP_LOGE(TAG, "sd_service_init falhou");
        vTaskDelay(pdMS_TO_TICKS(2000));
        return;
    }

    /* Registo assíncrono de arranque em ficheiro de log */
    sd_log_line_async(LOG_PATH, "BOOT OK");
    ESP_ERROR_CHECK(configure_led());

    while (1) {
        char buff[2048];
        sd_response_t resp;

        sd_status_t status = sd_read_file_sync(CONFIG_PATH,
                                               buff,
                                               sizeof(buff),
                                               pdMS_TO_TICKS(2000),
                                               &resp);
        
        if (status != SD_STATUS_OK) {
            ESP_LOGE(TAG, "sd_read_file_sync falhou (%s)", sd_status_str(status));
        } else {
            ESP_LOGI(TAG, "output read: %.*s\n", resp.bytes, buff);
        }

        /* Leitura e parse de ficheiro JSON de configuração */
        char json_buf[2048];
        cJSON *root = NULL;

        sd_status_t st = sd_read_json_sync(CONFIG_PATH,
                                           json_buf,
                                           sizeof(json_buf),
                                           pdMS_TO_TICKS(2000),
                                           &root);

        if (st != SD_STATUS_OK) {
            ESP_LOGE(TAG, "sd_read_json_sync falhou (%s)", sd_status_str(st));
        } else {
            /* Exemplo de extração de campos do JSON */
            cJSON *dev = cJSON_GetObjectItem(root, "deviceName");
            cJSON *smp = cJSON_GetObjectItem(root, "samplingMs");

            if (cJSON_IsString(dev)) {
                ESP_LOGI(TAG, "deviceName = %s", dev->valuestring);
            } else {
                ESP_LOGW(TAG, "deviceName ausente ou inválido");
            }

            if (cJSON_IsNumber(smp)) {
                ESP_LOGI(TAG, "samplingMs = %d", smp->valueint);
            } else {
                ESP_LOGW(TAG, "samplingMs ausente ou inválido");
            }

            /* Liberta a árvore JSON após utilização */
            cJSON_Delete(root);
        }

        change_led("red");    // Liga vermelho
        vTaskDelay(pdMS_TO_TICKS(2000));
    
        change_led("green");  // Liga verde
        vTaskDelay(pdMS_TO_TICKS(2000));
    
        change_led("yellow"); // Liga amarelo
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}
