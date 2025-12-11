#ifndef SDCARD_H
#define SDCARD_H

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize the SD card via SPI and mount the filesystem.
 *
 * Configures the SPI bus (or reuses it if already active) and mounts the FAT
 * partition at the default mount point "/sdcard".
 *
 * @return esp_err_t ESP_OK on success, or error code (e.g., ESP_ERR_TIMEOUT).
 */
esp_err_t sdcard_init(void);

/**
 * @brief Unmount the SD card and release filesystem resources.
 *
 * @note This implementation does NOT free the SPI bus, as it is assumed
 * to be shared with the TFT display.
 *
 * @return ESP_OK on successful unmount.
 */
esp_err_t sdcard_deinit(void);

/**
 * @brief Format the SD card (ERASES ALL DATA).
 *
 * The card must be successfully mounted before calling this function.
 * Uses the FAT32 filesystem.
 *
 * @return ESP_OK on success.
 */
esp_err_t sdcard_format(void);

/**
 * @brief Write or append a text string to a file.
 *
 * @param[in] path   Full file path (e.g., "/sdcard/data.txt").
 * @param[in] text   Null-terminated string content.
 * @param[in] append If true, appends to the end. If false, overwrites.
 * @return ESP_OK on success, ESP_FAIL or IO error on failure.
 */
esp_err_t sdcard_write_text(const char* path, const char* text, bool append);

/**
 * @brief Write a log line to a file (always in append mode).
 *
 * Automatically appends a newline character ('\n') to the string.
 *
 * @param[in] path Full file path.
 * @param[in] line String content (without the trailing \n).
 * @return ESP_OK on success.
 */
esp_err_t sdcard_write_line(const char* path, const char* line);

/**
 * @brief Read the entire file content into a buffer.
 *
 * Ensures the buffer is null-terminated ('\0') for safe string handling.
 *
 * @param[in]  path        File path to read.
 * @param[out] buffer      Pointer to the destination buffer.
 * @param[in]  buffer_size Total size of the buffer (including null terminator).
 * @return ESP_OK on success, ESP_ERR_NOT_FOUND if file missing.
 */
esp_err_t sdcard_read_file(const char* path, char* buffer, size_t buffer_size);

/**
 * @brief Delete a file from the SD card.
 *
 * @param[in] path Full path of the file to remove.
 * @return ESP_OK on success, ESP_ERR_NOT_FOUND or IO error otherwise.
 */
esp_err_t sdcard_delete_file(const char* path);

#ifdef __cplusplus
}
#endif

#endif  // SDCARD_H