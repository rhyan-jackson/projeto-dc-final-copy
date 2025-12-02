#include "wifi.h"

#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/err.h"
#include "lwip/sys.h"

// --- Configurações do Menuconfig (Para o modo AP de emergência) ---
#define AP_SSID CONFIG_ESP_WIFI_SSID
#define AP_PASS CONFIG_ESP_WIFI_PASSWORD
#define AP_CHANNEL CONFIG_ESP_WIFI_CHANNEL
#define MAX_CONN CONFIG_ESP_MAX_STA_CONN

// Quantas vezes tentar reconectar antes de desistir?
#define ESP_MAXIMUM_RETRY 3

static const char* TAG = "wifi";

// --- Estados Internos ---
// Usamos estes estados para comunicar o resultado final
enum { WIFI_STATUS_WAITING = 0, WIFI_STATUS_CONNECTED, WIFI_STATUS_FAIL };

// Variáveis Globais de Controlo (Volatile = podem mudar a qualquer momento por
// interrupção)
static volatile int s_wifi_status = WIFI_STATUS_WAITING;
static volatile int s_retry_num = 0;

// O "Cartão de Visita" de quem chamou a função (para sabermos quem acordar)
static TaskHandle_t s_caller_task_handle = NULL;

// ============================================================================
// 1. O GESTOR DE EVENTOS (O Assistente que trabalha em background)
// ============================================================================
static void event_handler(void* arg,
                          esp_event_base_t event_base,
                          int32_t event_id,
                          void* event_data) {
    // CASO A: Wi-Fi Iniciou -> Tenta Conectar
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    }
    // CASO B: Caiu ou Falhou a conexão
    else if (event_base == WIFI_EVENT &&
             event_id == WIFI_EVENT_STA_DISCONNECTED) {
        // CENÁRIO 1: FASE DE BOOT (A Main está à espera)
        if (s_caller_task_handle != NULL) {
            if (s_retry_num < ESP_MAXIMUM_RETRY) {
                esp_wifi_connect();
                s_retry_num++;
                ESP_LOGW(TAG,
                         "Tentativa %d de %d...",
                         s_retry_num,
                         ESP_MAXIMUM_RETRY);

                vTaskDelay(pdMS_TO_TICKS(5000));
            } else {
                // Desiste e acorda a Main para ela ligar o AP
                s_wifi_status = WIFI_STATUS_FAIL;
                xTaskNotifyGive(s_caller_task_handle);
            }
        }

        // CENÁRIO 2: FASE DE RUNTIME (O sistema já estava a rodar)
        else {
            // A rede caiu durante o uso normal.
            // NÃO incrementamos retry_num. NÃO desistimos.
            // Apenas tentamos voltar eternamente.
            ESP_LOGW(TAG, "Queda de Wi-Fi detetada! Tentando reconectar...");
            esp_wifi_connect();

            vTaskDelay(pdMS_TO_TICKS(2000));
        }
    }
    // CASO C: Conseguiu IP (Sucesso Absoluto)
    else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*)event_data;
        ESP_LOGI(TAG, "Conectado! IP:" IPSTR, IP2STR(&event->ip_info.ip));

        s_retry_num = 0;
        s_wifi_status = WIFI_STATUS_CONNECTED;

        // ACORDA O CHEFE!
        if (s_caller_task_handle != NULL) {
            xTaskNotifyGive(s_caller_task_handle);
        }
    }
    // CASO D: Apenas log para debug do AP
    else if (event_id == WIFI_EVENT_AP_STACONNECTED) {
        ESP_LOGI(TAG, "Cliente conectou-se ao nosso AP.");
    }
}

// ============================================================================
// 2. INICIALIZADOR BASE (Evita repetir código)
// ============================================================================
static void wifi_init_base(void) {
    static bool initialized = false;
    if (initialized) return;

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    // Cria objetos para ambos os modos (STA e AP)
    esp_netif_create_default_wifi_sta();
    esp_netif_create_default_wifi_ap();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    // Regista o nosso "Assistente" (event_handler) para ouvir o Wi-Fi e o IP
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, &event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, &event_handler, NULL, NULL));
    initialized = true;
}

// ============================================================================
// 3. MODO STATION (Conectar ao Router) - BLOQUEANTE
// ============================================================================
esp_err_t wifi_init_sta(const char* ssid, const char* pass) {
    wifi_init_base();

    // Reset das variáveis
    s_retry_num = 0;
    s_wifi_status = WIFI_STATUS_WAITING;

    // PASSO CRÍTICO: "Quem sou eu?"
    // Guardamos o Handle da tarefa atual (Main) para que o event_handler possa
    // nos notificar.
    s_caller_task_handle = xTaskGetCurrentTaskHandle();

    // Limpa qualquer notificação antiga que tenha ficado pendente
    ulTaskNotifyTake(pdTRUE, 0);

    // Configura SSID e Senha
    wifi_config_t wifi_config = {
        .sta =
            {
                .threshold.authmode = WIFI_AUTH_WPA2_PSK,
            },
    };
    strlcpy((char*)wifi_config.sta.ssid, ssid, sizeof(wifi_config.sta.ssid));
    strlcpy((char*)wifi_config.sta.password,
            pass,
            sizeof(wifi_config.sta.password));

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "A tentar conectar a %s... (Aguardando notificacao)", ssid);

    // --- BLOQUEIO (DORMIR) ---
    // O código PARA aqui. O processador vai fazer outras coisas.
    // Só acorda quando receber uma notificação (Give) ou se reiniciar.
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

    // --- ACORDOU! ---
    // Se chegamos aqui, é porque o event_handler nos acordou.
    s_caller_task_handle = NULL;  // Limpa o handle por segurança

    if (s_wifi_status == WIFI_STATUS_CONNECTED) {
        return ESP_OK;
    } else {
        ESP_LOGE(TAG, "Falha: Não foi possível conectar.");
        return ESP_FAIL;
    }
}

// ============================================================================
// 4. MODO SOFTAP (Fallback / Emergência)
// ============================================================================
void wifi_init_softap(void) {
    wifi_init_base();
    esp_wifi_stop();  // Garante que paramos tentativas anteriores de Station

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

    ESP_LOGI(TAG, "SoftAP iniciado: %s (IP: 192.168.4.1)", AP_SSID);
}