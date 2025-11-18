#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_rom_uart.h"

#include "cJSON.h"
#include "sdservice.h"
#include "led.h"
#include "dht20.h"
#include "tft.h"


#define LOG_PATH   "/sdcard/app.log"
#define CONFIG_PATH "/sdcard/config.json"

static const char *TAG = "MAIN";

/* Período de leitura do sensor em segundos (configurado via JSON) */
volatile uint32_t sensor_read_period_s = 1;

/* Nome do dispositivo carregado da configuração */
#define DEVICE_NAME_MAX_LEN 64
static char device_name[DEVICE_NAME_MAX_LEN] = "esp32c6";

/* Últimos valores lidos do DHT20, acessíveis por outras tasks */
static float last_temperature_c = 0.0f;
static float last_humidity_percent = 0.0f;

/* Handle da task principal para Task Notification a partir da task de configuração */
static TaskHandle_t main_task_handle = NULL;
/*
#if CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG
#include "driver/usb_serial_jtag.h"
#endif
#if CONFIG_ESP_CONSOLE_USB_CDC
#include "tinyusb.h"
#include "tusb_cdc_acm.h"
#endif

static void console_flush(void)
{
    fflush(stdout);                  // flush stdio buffers

    #if CONFIG_ESP_CONSOLE_UART
        esp_rom_output_tx_wait_idle(CONFIG_ESP_CONSOLE_UART_NUM);   // ROM UART flush, no driver needed
    #elif CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG
        esp_usb_serial_jtag_flush();                              // flush USB-Serial-JTAG
    #elif CONFIG_ESP_CONSOLE_USB_CDC
        tinyusb_cdcacm_write_flush();                             // flush USB-CDC (TinyUSB)
    #endif
}
*/

/* Converte código de erro do serviço SD para string legível */
static const char* sd_status_str(sd_status_t s)
{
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

/* Task que lê o ficheiro JSON de configuração e preenche variáveis globais */
static void config_task(void *pvParameters)
{
    (void) pvParameters;

    char json_buf[2048];
    cJSON *root = NULL;

    sd_status_t st = sd_read_json_sync(CONFIG_PATH,
                                       json_buf,
                                       sizeof(json_buf),
                                       pdMS_TO_TICKS(5000),
                                       &root);

    if (st != SD_STATUS_OK || root == NULL) {
        ESP_LOGE(TAG, "sd_read_json_sync falhou (%s)", sd_status_str(st));
    } else {
        /* Extrai campos relevantes do JSON */
        cJSON *dev = cJSON_GetObjectItem(root, "deviceName");
        cJSON *smp = cJSON_GetObjectItem(root, "samplingMs");

        if (cJSON_IsString(dev) && dev->valuestring != NULL) {
            /* Copia deviceName para a variável global */
            strncpy(device_name, dev->valuestring, DEVICE_NAME_MAX_LEN - 1);
            device_name[DEVICE_NAME_MAX_LEN - 1] = '\0';
            ESP_LOGI(TAG, "deviceName = %s", device_name);
        } else {
            ESP_LOGW(TAG, "deviceName ausente ou inválido");
        }

        if (cJSON_IsNumber(smp) && smp->valuedouble > 0) {
            /* Converte samplingMs em segundos para controlar o período da leitura do sensor */
            uint32_t sampling_ms = (uint32_t) smp->valuedouble;
            sensor_read_period_s = sampling_ms / 1000;
            if (sensor_read_period_s == 0) {
                sensor_read_period_s = 1; // garante pelo menos 1 segundo
            }
            ESP_LOGI(TAG, "samplingMs = %u (sensor_read_period_s = %lu s)",
                     sampling_ms, (unsigned long) sensor_read_period_s);
        } else {
            ESP_LOGW(TAG, "samplingMs ausente ou inválido");
        }

        /* Liberta a árvore JSON após utilização */
        cJSON_Delete(root);
    }

    /* Notifica a task principal de que a configuração foi lida e variáveis foram atualizadas */
    if (main_task_handle != NULL) {
        xTaskNotifyGive(main_task_handle);
    }

    /* Neste exemplo a task termina após carregar a configuração */
    vTaskDelete(NULL);
}

/* Task que faz leitura periódica do DHT20 e atualiza os últimos valores globais */
/* Task que faz leitura periódica do DHT20 e atualiza os últimos valores globais */
static void sensor_task(void *pvParameters)
{
    (void) pvParameters;

    float temperature = 0.0f;
    float humidity = 0.0f;

    while (1) {
        // Lê o sensor
        esp_err_t err = dht20_read_auto(&temperature, &humidity);
        if (err == ESP_OK) {
            last_temperature_c = temperature;
            last_humidity_percent = humidity;
            ESP_LOGI(TAG, "DHT20: T = %.2f C, H = %.2f %%", temperature, humidity);
        } else {
            ESP_LOGE(TAG, "Falha ao ler DHT20 (err=%d)", (int) err);
        }
        /*
        console_flush();
        ESP_LOGI(TAG, "a mimir zzz por %lu s...", (unsigned long)sensor_read_period_s);
        console_flush();

        // RTC Timer wakeup e light sleep
        esp_sleep_enable_timer_wakeup(sensor_read_period_s * 1000000ULL);
        esp_light_sleep_start();
        */

        vTaskDelay(pdMS_TO_TICKS(sensor_read_period_s * 1000));
    }
}

/* Task dedicada ao LED que apenas faz um ciclo simples de cores */
static void led_blink_task(void *pvParameters)
{
    (void) pvParameters;

    while (1) {
        set_led(16, 0, 0);    // Liga vermelho
        vTaskDelay(pdMS_TO_TICKS(5000));

        set_led(0, 16, 0);  // Liga verde
        vTaskDelay(pdMS_TO_TICKS(5000));

        blink_led(16, 16, 0, 100); // Liga amarelo
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}

void app_main(void)
{
    /* Guarda o handle da própria task para ser notificada pela task de configuração */
    main_task_handle = xTaskGetCurrentTaskHandle();

    /* Inicializa o serviço SD (task + fila + montagem do cartão) */
    if (sd_service_init() != ESP_OK) {
        ESP_LOGE(TAG, "sd_service_init falhou");
        vTaskDelay(pdMS_TO_TICKS(2000));
    }

    /* Registo assíncrono de arranque em ficheiro de log */
    sd_log_line_async(LOG_PATH, "BOOT OK");

    /* Task de configuração: lê o JSON primeiro e define as variáveis globais */
    if (xTaskCreate(config_task, "config_task", 4096, NULL, 5, NULL) != pdPASS) {
        ESP_LOGE(TAG, "Falha ao criar config_task");
        /* Sem configuração não faz sentido continuar; entra em loop de erro */
        while (1) {
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }

    ESP_LOGI(TAG, "Aguardando leitura de configuração em %s ...", CONFIG_PATH);

    /* Espera até ser notificada de que a configuração foi carregada */
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    ESP_LOGI(TAG, "Configuração concluída. deviceName=\"%s\", sensor_read_period_s=%lu",
             device_name, (unsigned long) sensor_read_period_s);

    ESP_ERROR_CHECK(tft_backlight_init());

    /* Inicializa o módulo de LED numa task separada, outras tasks podem trocar a cor pelo change_led() */
    ESP_ERROR_CHECK(init_led());
    if (xTaskCreate(led_blink_task, "led_blink_task", 2048, NULL, 5, NULL) != pdPASS) {
        ESP_LOGE(TAG, "Falha ao criar led_blink_task");
    }

    /* Inicializa o sensor DHT20 e cria uma task dedicada à leitura periódica */
    ESP_ERROR_CHECK(dht20_init_auto());
    if (xTaskCreate(sensor_task, "sensor_task", 4096, NULL, 5, NULL) != pdPASS) {
        ESP_LOGE(TAG, "Falha ao criar sensor_task");
    }

    /* app_main não precisa fazer mais nada; apenas mantém a task viva */

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
