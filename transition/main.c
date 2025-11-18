#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_log.h"

#include "wifi_manager.h"
#include "rest_server.h"
// FUTURO: #include "sdservice.h"
// FUTURO: #include "dht20.h"
// FUTURO: #include "mqtt_client_app.h"  // exemplo de módulo MQTT teu

static const char *TAG = "main";

void app_main(void)
{
    ESP_LOGI(TAG, "Arranque do sistema");

    // 1) Inicializa Wi-Fi (NVS, netif, event handlers)
    if (wifi_manager_init() != ESP_OK) {
        ESP_LOGE(TAG, "Erro ao inicializar wifi_manager");
        return;
    }

    // 2) Arranca SoftAP (modo atual do projeto)
    if (wifi_manager_start_ap() != ESP_OK) {
        ESP_LOGE(TAG, "Erro ao iniciar SoftAP");
        return;
    }

    // 3) Inicia o servidor REST
    if (rest_server_start() != ESP_OK) {
        ESP_LOGE(TAG, "Erro ao iniciar servidor REST");
        return;
    }

    // 4) FUTURO: inicializar aqui o resto do sistema
    //    - sdservice_init();
    //    - dht20_init();
    //    - tasks de leitura de sensores / logging no SD
    //    - no futuro, iniciar STA + MQTT (quando tiveres IP em STA)

    while (1) {
        // Apenas um "heartbeat" básico
        wifi_manager_state_t st = wifi_manager_get_state();
        ESP_LOGD(TAG, "Estado Wi-Fi: %d", (int)st);

        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}
