// sdcard.h
#ifndef SDCARD_H
#define SDCARD_H

#include "esp_err.h"
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// Mount SD card at /sdcard using SPI
esp_err_t sdcard_init(void);

// Unmount SD card and free the SPI bus
esp_err_t sdcard_deinit(void);

// Format the card (ERASES ALL DATA). SD must be mounted.
esp_err_t sdcard_format(void);

// Write a text buffer to a file
// If append = true, the data is appended to the end of the file.
// If append = false, the file is overwritten.
esp_err_t sdcard_write_text(const char *path, const char *text, bool append);

// Write a single log line (adds '\n' automatically, always appends)
esp_err_t sdcard_write_line(const char *path, const char *line);

// Read the entire file into buffer (null-terminated).
// buffer_size includes the space for the terminating '\0'.
esp_err_t sdcard_read_file(const char *path, char *buffer, size_t buffer_size);

#ifdef __cplusplus
}
#endif

#endif // SDCARD_H
