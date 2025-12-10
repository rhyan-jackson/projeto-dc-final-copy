// sdcard.h
#ifndef SDCARD_H
#define SDCARD_H

#include "esp_err.h"
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize the SD card via SPI and mount the filesystem.
 * * Configures the SPI bus (or reuses it if already active) and mounts the FAT 
 * partition at the default mount point "/sdcard".
 * * @return ESP_OK on success, or error code (e.g., ESP_ERR_TIMEOUT, ESP_FAIL).
 */
esp_err_t sdcard_init(void);

/**
 * @brief Unmount the SD card and release filesystem resources.
 * * Note: Depending on the low-level implementation, this might not free the 
 * SPI bus if it is shared with other devices (e.g., a TFT Display).
 * * @return ESP_OK on successful unmount.
 */
esp_err_t sdcard_deinit(void);

/**
 * @brief Format the SD card (ERASES ALL DATA).
 * * The card must be successfully mounted (sdcard_init) before calling this function.
 * Uses the FAT32 filesystem.
 * * @return ESP_OK on success.
 */
esp_err_t sdcard_format(void);

/**
 * @brief Write or append a text string to a file.
 * * @param path Full file path (e.g., "/sdcard/data.txt").
 * @param text Null-terminated string content.
 * @param append If true, appends to the end of the file. If false, overwrites the file.
 * @return ESP_OK on success, ESP_FAIL or IO error on failure.
 */
esp_err_t sdcard_write_text(const char *path, const char *text, bool append);

/**
 * @brief Write a log line to a file (always in append mode).
 * * This function automatically adds a newline character ('\n') to the end of the string.
 * Ideal for sequential logging.
 * * @param path Full file path.
 * @param line String content (without the trailing \n).
 * @return ESP_OK on success.
 */
esp_err_t sdcard_write_line(const char *path, const char *line);

/**
 * @brief Read the entire file content into a buffer.
 * * The function ensures the buffer will be null-terminated ('\0') for safe string handling.
 * * @param path File path to read.
 * @param buffer Pointer to the destination buffer.
 * @param buffer_size Total size of the buffer (must include space for the terminating '\0').
 * @return ESP_OK on success, ESP_ERR_NOT_FOUND if the file does not exist.
 */
esp_err_t sdcard_read_file(const char *path, char *buffer, size_t buffer_size);

/**
 * @brief Delete a file from the SD card.
 * * Removes the file from the FAT filesystem (unlinks it).
 * * @param path Full path of the file to remove (e.g., "/sdcard/temp.log").
 * @return ESP_OK on success, ESP_ERR_NOT_FOUND if the file does not exist, or IO error.
 */
esp_err_t sdcard_delete_file(const char* path);

#ifdef __cplusplus
}
#endif

#endif // SDCARD_H