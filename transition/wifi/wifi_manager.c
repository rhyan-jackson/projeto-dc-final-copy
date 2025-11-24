#include <string.h>
#include "wifi_manager.h"

#include "nvs_flash.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"

static const char *TAG = "wifi_manager";

static wifi_manager_state_t s_wifi_state = WIFI_MANAGER_STATE_INIT;
static esp_netif_t *s_netif_ap  = NULL;
static esp_netif_t *s_netif_sta = NULL;   // FUTURO: para STA

// ----------- CONFIGURAÇÃO AP POR DEFEITO (podes mudar aqui) -----------

#define WIFI_AP_SSID      "ESP32C6_AP"
#define WIFI_AP_PASS      "12345678"      // "" => rede aberta
#define WIFI_AP_CHANNEL   1
#define WIFI_AP_MAX_CONN  4

// ----------- FUNÇÕES INTERNAS AUXILIARES -----------

static esp_err_t nvs_init_safe(void)
{
    esp_err_t ret = nvs_flash_init();

    if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
        ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {

        ESP_LOGW(TAG, "NVS cheio ou versão nova, a apagar...");
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }

    return ret;
}

// Handler de eventos do Wi-Fi (para AP e, no futuro, STA)
static void wifi_event_handler(void *arg,
                               esp_event_base_t event_base,
                               int32_t event_id,
                               void *event_data)
{
    if (event_base == WIFI_EVENT) {
        switch (event_id) {
        case WIFI_EVENT_AP_START:
            ESP_LOGI(TAG, "SoftAP START");
            s_wifi_state = WIFI_MANAGER_STATE_AP_RUNNING;
            break;

        case WIFI_EVENT_AP_STOP:
            ESP_LOGI(TAG, "SoftAP STOP");
            // Se só tinhas AP, voltas a INIT; se tiveres STA também,
            // aqui no futuro podes decidir outro estado.
            s_wifi_state = WIFI_MANAGER_STATE_INIT;
            break;

        case WIFI_EVENT_AP_STACONNECTED:
            ESP_LOGI(TAG, "Station conectou ao AP");
            break;

        case WIFI_EVENT_AP_STADISCONNECTED:
            ESP_LOGI(TAG, "Station desconectou do AP");
            break;

        // -------- FUTURO: eventos de STA ----------
        // case WIFI_EVENT_STA_START:
        // case WIFI_EVENT_STA_CONNECTED:
        // case WIFI_EVENT_STA_DISCONNECTED:
        //   aqui irás tratar reconexões, etc.
        //   e mudarás s_wifi_state para CONNECTING/CONNECTED/ERROR.
        //   break;

        default:
            ESP_LOGD(TAG, "Evento Wi-Fi não tratado: %d", event_id);
            break;
        }
    }
}

// Handler de eventos de IP (futuro: para STA)
static void ip_event_handler(void *arg,
                             esp_event_base_t event_base,
                             int32_t event_id,
                             void *event_data)
{
    // Hoje não usas IP para AP, mas no STA vais precisar:
    // - IP_EVENT_STA_GOT_IP: quando STA recebe IP do router
    // - IP_EVENT_STA_LOST_IP: quando o IP é perdido
    //
    // Exemplo futuro:
    // if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
    //     ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
    //     ESP_LOGI(TAG, "STA GOT IP: " IPSTR, IP2STR(&event->ip_info.ip));
    //     s_wifi_state = WIFI_MANAGER_STATE_STA_CONNECTED;
    //     // AQUI: podes chamar mqtt_start(...) no futuro.
    // }
}

// ----------- IMPLEMENTAÇÃO DA API PÚBLICA -----------

wifi_manager_state_t wifi_manager_get_state(void)
{
    return s_wifi_state;
}

esp_err_t wifi_manager_init(void)
{
    esp_err_t ret;

    // 1) NVS
    ret = nvs_init_safe();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao inicializar NVS (%s)", esp_err_to_name(ret));
        s_wifi_state = WIFI_MANAGER_STATE_ERROR;
        return ret;
    }

    // 2) Rede e event loop
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    // Cria interface de AP
    s_netif_ap = esp_netif_create_default_wifi_ap();

    // FUTURO:
    // - Aqui podes também criar a interface STA:
    //   s_netif_sta = esp_netif_create_default_wifi_sta();

    // 3) Inicializa Wi-Fi
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    // 4) Regista handlers de eventos
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT,
        ESP_EVENT_ANY_ID,
        &wifi_event_handler,
        NULL,
        NULL
    ));

    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        IP_EVENT,
        ESP_EVENT_ANY_ID,
        &ip_event_handler,
        NULL,
        NULL
    ));

    // Não definimos modo aqui ainda; só quando chamarmos start_ap() ou start_sta()
    s_wifi_state = WIFI_MANAGER_STATE_INIT;

    ESP_LOGI(TAG, "wifi_manager inicializado (AP pronto a arrancar)");
    return ESP_OK;
}

esp_err_t wifi_manager_start_ap(void)
{
    // Configuração do SoftAP
    wifi_config_t ap_config = { 0 };

    strcpy((char *)ap_config.ap.ssid, WIFI_AP_SSID);
    ap_config.ap.ssid_len = strlen(WIFI_AP_SSID);

    strcpy((char *)ap_config.ap.password, WIFI_AP_PASS);
    ap_config.ap.channel = WIFI_AP_CHANNEL;
    ap_config.ap.max_connection = WIFI_AP_MAX_CONN;
    ap_config.ap.authmode = WIFI_AUTH_WPA_WPA2_PSK;

    if (strlen(WIFI_AP_PASS) == 0) {
        ap_config.ap.authmode = WIFI_AUTH_OPEN;
    }

    // PMF desactivado para simplificar
    ap_config.ap.pmf_cfg.required = false;

    // Aqui escolhemos o modo AP apenas.
    // FUTURO:
    // - Quando tiveres STA, podes trocar para WIFI_MODE_APSTA ou
    //   ter uma lógica que escolhe AP/STA/APSTA consoante configuração.
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "SoftAP iniciado. SSID:%s PASS:%s CH:%d",
             WIFI_AP_SSID, WIFI_AP_PASS, WIFI_AP_CHANNEL);

    // O estado é atualizado quando o evento WIFI_EVENT_AP_START chegar,
    // mas aqui já podemos considerar que a operação correu bem.
    return ESP_OK;
}

// ----------- STUBS FUTUROS (para não partires nada agora) -----------

esp_err_t wifi_manager_start_sta(const char *ssid, const char *password)
{
    // Hoje: ainda não implementado.
    // Amanhã:
    //  - guardar ssid/pass em variáveis estáticas
    //  - setar WIFI_MODE_STA ou WIFI_MODE_APSTA
    //  - esp_wifi_set_config(WIFI_IF_STA, ...)
    //  - esp_wifi_start() se ainda não tiver sido chamado
    //  - esp_wifi_connect()
    ESP_LOGW(TAG, "wifi_manager_start_sta() ainda não implementado");
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t wifi_manager_get_sta_ip(char *ip_buf, size_t ip_buf_len)
{
    // Hoje: STA não usado, por isso devolvemos erro.
    // Amanhã:
    //  - usar esp_netif_get_ip_info(s_netif_sta, &ip_info)
    //  - formatar IP para string
    if (!ip_buf || ip_buf_len == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    ip_buf[0] = '\0';
    return ESP_ERR_NOT_SUPPORTED;
}

void wifi_manager_stop_all(void)
{
    // Hoje: apenas paramos o Wi-Fi e limpamos estado.
    // Amanhã:
    //  - podes ter mais lógica (desregistar handlers, etc.)
    esp_wifi_stop();
    s_wifi_state = WIFI_MANAGER_STATE_INIT;
    ESP_LOGI(TAG, "Wi-Fi parado (AP/STA)");
}
