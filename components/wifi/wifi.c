#include "wifi.h"
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_mac.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "lwip/err.h"
#include "lwip/sys.h"
#include "nvs.h" // Required to handle nvs_handle
#include "sdkconfig.h" // Important to read Kconfig configurations

// --- Kconfig Configurations (Defined in wifi.c for isolation) ---
#define AP_SSID      CONFIG_ESP_WIFI_SSID
#define AP_PASS      CONFIG_ESP_WIFI_PASSWORD
#define AP_CHANNEL   CONFIG_ESP_WIFI_CHANNEL
#define MAX_CONN     CONFIG_ESP_MAX_STA_CONN

#ifdef CONFIG_ESP_GTK_REKEYING_ENABLE
    #define GTK_REKEY_INTERVAL CONFIG_ESP_GTK_REKEY_INTERVAL
#else
    #define GTK_REKEY_INTERVAL 0
#endif

static const char *TAG = "wifi";

/**
 * @brief Internal handler for Wi-Fi events.
 * Static ensures it remains private to this file.
 */
static void wifi_event_handler(void* arg, esp_event_base_t event_base,
                                    int32_t event_id, void* event_data)
{
    if (event_id == WIFI_EVENT_AP_STACONNECTED) {
        wifi_event_ap_staconnected_t* event = (wifi_event_ap_staconnected_t*) event_data;
        ESP_LOGI(TAG, "Station connected! MAC:"MACSTR" AID=%d",
                 MAC2STR(event->mac), event->aid);
    } else if (event_id == WIFI_EVENT_AP_STADISCONNECTED) {
        wifi_event_ap_stadisconnected_t* event = (wifi_event_ap_stadisconnected_t*) event_data;
        ESP_LOGI(TAG, "Station disconnected. MAC:"MACSTR" AID=%d",
                 MAC2STR(event->mac), event->aid);
    }
}

/**
 * @brief Checks if NVS was initialized correctly.
 * Attempts to open the default storage. If it fails with NOT_INITIALIZED,
 * it blocks the process and warns the user.
 */
static void require_nvs_active(void)
{
    nvs_handle_t my_handle;
    esp_err_t err = nvs_open("storage", NVS_READONLY, &my_handle);

    if (err == ESP_ERR_NVS_NOT_INITIALIZED) {
        ESP_LOGE(TAG, "CRITICAL ERROR: NVS was not initialized!");
        ESP_LOGE(TAG, "Please execute nvs_flash_init() in app_main before starting Wi-Fi.");
        ESP_LOGE(TAG, "The system will be aborted to avoid undefined behavior.");
        
        // Optional: Halt the ESP here or restart
        abort(); 
    } else {
        // If opened (ESP_OK) or another error occurred (e.g., not found), 
        // it means the NVS driver itself is running. We close the handle.
        nvs_close(my_handle);
    }
}

void wifi_init_softap(void)
{
    // 1. Safety Check
    require_nvs_active();

    // Initialize the network layer
    ESP_ERROR_CHECK(esp_netif_init());
    
    // Create the event loop (if not already created in main, this check avoids errors, 
    // though ideally main manages the primary loop if there are other components)
    esp_err_t err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_ERROR_CHECK(err); 
    }

    // Create the default Wi-Fi interface for AP
    esp_netif_create_default_wifi_ap();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT,
                                                        ESP_EVENT_ANY_ID,
                                                        &wifi_event_handler,
                                                        NULL,
                                                        NULL));

    wifi_config_t wifi_config = {
        .ap = {
            .ssid = AP_SSID,
            .ssid_len = strlen(AP_SSID),
            .channel = AP_CHANNEL,
            .password = AP_PASS,
            .max_connection = MAX_CONN,
            .gtk_rekey_interval = GTK_REKEY_INTERVAL,
            .authmode = WIFI_AUTH_WPA2_PSK,
            .pmf_cfg = {
                    .required = true,
            },
        },
    };

    if (strlen(AP_PASS) == 0) {
        wifi_config.ap.authmode = WIFI_AUTH_OPEN;
    }

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "SoftAP started. SSID:%s | Channel:%d", AP_SSID, AP_CHANNEL);
}