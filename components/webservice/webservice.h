#ifndef WEB_SERVICE_H
#define WEB_SERVICE_H

#include "esp_err.h"
#include "esp_http_server.h"

/**
 * @brief Starts the HTTPS web server.
 *
 * Initializes the HTTPD server with SSL security context.
 * Registers handlers for System API, Configuration Saving, and Static File
 * Serving.
 *
 * @note Assumes that the SD card service is initialized (for serving files)
 * and Wi-Fi is active.
 *
 * @return httpd_handle_t Handle to the server instance, or NULL on failure.
 */
httpd_handle_t start_webserver(void);

/**
 * @brief Stops the web server and frees resources.
 * @param[in] server The handle of the server to stop.
 */
void stop_webserver(httpd_handle_t server);

#endif