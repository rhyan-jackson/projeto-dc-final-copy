#ifndef WIFI_H
#define WIFI_H

#include "esp_err.h"

/**
 * @brief Attempts to connect to an existing Wi-Fi network (Station Mode).
 *
 * This function blocks execution until a connection is established or the
 * retry limit is reached.
 *
 * @param[in] ssid The network SSID (name).
 * @param[in] pass The network password.
 * @return ESP_OK if connected successfully, ESP_FAIL otherwise.
 */
esp_err_t wifi_init_sta(const char* ssid, const char* pass);

/**
 * @brief Starts Wi-Fi in SoftAP (Access Point) mode.
 *
 * Used as a fallback when Station mode fails. Uses configurations defined
 * in the project menuconfig.
 */
void wifi_init_softap(void);

#endif  // WIFI_H