#ifndef WIFI_H
#define WIFI_H

/**
 * @brief Inicializa o Wi-Fi no modo SoftAP (Access Point).
 * As configurações (SSID, Senha) são puxadas do Menuconfig (Kconfig).
 */
void wifi_init_softap(void);

#endif // WIFI_H