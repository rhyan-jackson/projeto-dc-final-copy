#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include "esp_err.h"
#include "esp_netif.h"

// Estado "lógico" do Wi-Fi para a tua aplicação
typedef enum {
    WIFI_MANAGER_STATE_INIT = 0,       // Ainda a iniciar / não começou nada
    WIFI_MANAGER_STATE_AP_RUNNING,     // SoftAP a correr
    WIFI_MANAGER_STATE_STA_CONNECTING, // Futuro: a tentar ligar em STA
    WIFI_MANAGER_STATE_STA_CONNECTED,  // Futuro: ligado em STA com IP
    WIFI_MANAGER_STATE_ERROR           // Algum erro grave
} wifi_manager_state_t;

/**
 * @brief Inicializa NVS, esp_netif, event loop e Wi-Fi.
 *
 * - Não inicia AP nem STA ainda.
 * - Regista handlers de eventos para Wi-Fi e IP.
 * - Deixa tudo pronto para chamares start_ap() ou (no futuro) start_sta().
 *
 * A ideia é chamar isto cedo no app_main().
 */
esp_err_t wifi_manager_init(void);

/**
 * @brief Arranca o SoftAP com configurações por defeito.
 *
 * - Hoje: é o que realmente vais usar.
 * - Amanhã: podes ter outra função start_ap_com_config(...)
 *   que recebe SSID/PASS dinamicamente.
 */
esp_err_t wifi_manager_start_ap(void);

/**
 * @brief Devolve o estado atual "alto nível" do Wi-Fi.
 *
 * - Útil para o resto do código (ex: saber se já estamos
 *   em AP ou, no futuro, se STA está ligado para iniciar MQTT).
 */
wifi_manager_state_t wifi_manager_get_state(void);

/**
 * @brief (Futuro) Iniciar STA para ligar a um router Wi-Fi.
 *
 * - Por enquanto podemos só declarar.
 * - Quando fores implementar STA, é só preencher esta função.
 *
 * @param ssid     SSID do router
 * @param password Password do router
 */
esp_err_t wifi_manager_start_sta(const char *ssid, const char *password);

/**
 * @brief (Futuro) Obter IP da interface STA, em formato string.
 *
 * - Útil para debug ou para mostrar na REST API.
 */
esp_err_t wifi_manager_get_sta_ip(char *ip_buf, size_t ip_buf_len);

/**
 * @brief (Opcional/futuro) Parar tudo (AP, STA, etc.)
 */
void wifi_manager_stop_all(void);

#endif // WIFI_MANAGER_H
