#include "wifi.h"

#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led.h"
#include "lwip/err.h"
#include "lwip/sys.h"
#include "shared.h"

// Configuration Constants
#define AP_SSID CONFIG_ESP_WIFI_SSID
#define AP_PASS CONFIG_ESP_WIFI_PASSWORD
#define AP_CHANNEL CONFIG_ESP_WIFI_CHANNEL
#define MAX_CONN CONFIG_ESP_MAX_STA_CONN
#define ESP_MAXIMUM_RETRY 3

static const char* TAG = "wifi";

enum { WIFI_STATUS_WAITING = 0, WIFI_STATUS_CONNECTED, WIFI_STATUS_FAIL };
static volatile int s_wifi_status = WIFI_STATUS_WAITING;
static volatile int s_retry_num = 0;
static TaskHandle_t s_caller_task_handle = NULL;

extern volatile global_data_t global_data;

// Helper: Updates the count of clients connected to our AP
static void update_ap_info(void) {
    wifi_sta_list_t wifi_sta_list;
    wifi_sta_list.num = 0;
    if (esp_wifi_ap_get_sta_list(&wifi_sta_list) == ESP_OK) {
        global_data.wifi_ap_clients = wifi_sta_list.num;
    }
}

// Helper: Updates the signal strength (RSSI) when connected as Station
static void update_rssi(void) {
    wifi_ap_record_t ap_info;
    if (esp_wifi_sta_get_ap_info(&ap_info) == ESP_OK) {
        global_data.wifi_rssi = ap_info.rssi;
    } else {
        global_data.wifi_rssi = 0;
    }
}

// --- Event Handler ---
static void event_handler(void* arg,
                          esp_event_base_t event_base,
                          int32_t event_id,
                          void* event_data) {
    // 1. Wi-Fi Events
    if (event_base == WIFI_EVENT) {
        switch (event_id) {
            case WIFI_EVENT_STA_START:
                led_report_state(LED_STATE_TRANSMISSION);
                esp_wifi_connect();
                break;

            case WIFI_EVENT_STA_DISCONNECTED:
                led_report_state(LED_STATE_ERROR);

                // Clear Global State
                global_data.wifi_is_station = false;
                strcpy((char*)global_data.wifi_sta_ip, "0.0.0.0");
                global_data.wifi_rssi = 0;

                // Logic: Retry during boot vs Auto-reconnect during runtime
                if (s_caller_task_handle != NULL) {  // BOOT PHASE
                    if (s_retry_num < ESP_MAXIMUM_RETRY) {
                        esp_wifi_connect();
                        s_retry_num++;
                        ESP_LOGW(
                            TAG, "Retry %d/%d", s_retry_num, ESP_MAXIMUM_RETRY);
                        led_report_state(LED_STATE_TRANSMISSION);
                        vTaskDelay(pdMS_TO_TICKS(5000));
                    } else {
                        s_wifi_status = WIFI_STATUS_FAIL;
                        xTaskNotifyGive(s_caller_task_handle);  // Release Main
                    }
                } else {  // RUNTIME PHASE
                    ESP_LOGW(TAG, "Connection lost. Reconnecting...");
                    led_report_state(LED_STATE_TRANSMISSION);
                    esp_wifi_connect();
                    vTaskDelay(pdMS_TO_TICKS(2000));
                }
                break;

            case WIFI_EVENT_AP_STACONNECTED:
            case WIFI_EVENT_AP_STADISCONNECTED:
                update_ap_info();
                break;
        }
    }

    // 2. IP Events (Successful Connection)
    else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*)event_data;
        ESP_LOGI(TAG, "Connected! IP:" IPSTR, IP2STR(&event->ip_info.ip));

        // Update Globals
        global_data.wifi_is_station = true;
        sprintf(
            (char*)global_data.wifi_sta_ip, IPSTR, IP2STR(&event->ip_info.ip));
        update_rssi();

        s_retry_num = 0;
        s_wifi_status = WIFI_STATUS_CONNECTED;
        led_report_state(LED_STATE_NORMAL);

        if (s_caller_task_handle != NULL) {
            xTaskNotifyGive(s_caller_task_handle);  // Release Main
        }
    }
}

static void wifi_init_base(void) {
    static bool initialized = false;
    if (initialized) return;

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    esp_netif_create_default_wifi_ap();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, &event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, &event_handler, NULL, NULL));
    initialized = true;

    // Reset Globals
    strcpy((char*)global_data.wifi_sta_ip, "0.0.0.0");
    strcpy((char*)global_data.wifi_ap_ip, "0.0.0.0");
    global_data.wifi_ap_clients = 0;
    global_data.wifi_rssi = 0;
    global_data.wifi_is_station = false;
    global_data.wifi_is_softap = false;
}

esp_err_t wifi_init_sta(const char* ssid, const char* pass) {
    led_rainbow_stop();

    wifi_init_base();

    // Reset flags before start
    global_data.wifi_is_softap = false;
    global_data.wifi_is_station = false;

    s_retry_num = 0;
    s_wifi_status = WIFI_STATUS_WAITING;
    s_caller_task_handle = xTaskGetCurrentTaskHandle();
    ulTaskNotifyTake(pdTRUE, 0);  // Clear any pending notifications

    wifi_config_t wifi_config = {
        .sta = {.threshold.authmode = WIFI_AUTH_WPA2_PSK}};
    strlcpy((char*)wifi_config.sta.ssid, ssid, sizeof(wifi_config.sta.ssid));
    strlcpy((char*)wifi_config.sta.password,
            pass,
            sizeof(wifi_config.sta.password));

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    // Enable power saving for DTIM
    esp_wifi_set_ps(WIFI_PS_MIN_MODEM);

    ESP_LOGI(TAG, "Connecting to %s...", ssid);

    // Block here until Connected or Failed
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

    s_caller_task_handle = NULL;

    if (s_wifi_status == WIFI_STATUS_CONNECTED) return ESP_OK;

    led_report_state(LED_STATE_ERROR);
    return ESP_FAIL;
}

void wifi_init_softap(void) {
    led_rainbow_start();  // AP Mode Visual Indication

    wifi_init_base();
    esp_wifi_stop();  // Stop any previous mode

    global_data.wifi_is_softap = true;
    global_data.wifi_is_station = false;

    wifi_config_t wifi_config = {
        .ap = {.ssid = AP_SSID,
               .ssid_len = strlen(AP_SSID),
               .channel = AP_CHANNEL,
               .password = AP_PASS,
               .max_connection = MAX_CONN,
               .authmode = WIFI_AUTH_WPA2_PSK},
    };
    if (strlen(AP_PASS) == 0) wifi_config.ap.authmode = WIFI_AUTH_OPEN;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    // Fixed IP for AP
    strcpy((char*)global_data.wifi_ap_ip, "192.168.4.1");

    ESP_LOGI(TAG, "SoftAP started.");
}