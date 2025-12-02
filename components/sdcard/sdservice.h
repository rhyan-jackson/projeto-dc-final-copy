#ifndef SD_SERVICE_H
#define SD_SERVICE_H

#include <stdbool.h>
#include <stddef.h>

#include "cJSON.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Opaque handle for file operations (hides FILE*) */
typedef void* sd_file_handle_t;

typedef enum {
    SD_STATUS_OK = 0,
    SD_STATUS_ERR_NOT_MOUNTED,
    SD_STATUS_ERR_IO,
    SD_STATUS_ERR_TIMEOUT,
    SD_STATUS_ERR_INVALID_ARG,
    SD_STATUS_ERR_BUSY,
    SD_STATUS_ERR_NO_SPACE,
    SD_STATUS_ERR_INTERNAL,
    SD_STATUS_ERR_PARSE_JSON,
    SD_STATUS_ERR_FILE_NOT_FOUND
} sd_status_t;

typedef struct {
    sd_status_t status;
    size_t bytes;
} sd_response_t;

/* --- Init --- */
esp_err_t sd_service_init(void);

/* --- Queue-based Operations (Async/Sync Writes) --- */
esp_err_t sd_log_line_async(const char* path, const char* line);

sd_status_t sd_write_file_sync(const char* path,
                               const void* data,
                               size_t len,
                               bool append,
                               TickType_t timeout,
                               sd_response_t* out);

sd_status_t sd_read_json_sync(const char* path,
                              char* buf,
                              size_t buf_size,
                              TickType_t timeout,
                              cJSON** out_root);

/* --- Direct Streaming Operations (Mutex Protected) --- */

/* Opens a file for reading. Returns SD_STATUS_OK on success. */
sd_status_t sd_open_read_sync(const char* path, sd_file_handle_t* handle_out);

/* Reads a chunk from an open file handle. */
sd_status_t sd_read_chunk_sync(sd_file_handle_t handle,
                               void* buf,
                               size_t max_len,
                               size_t* bytes_read_out);

/* Closes the file handle. */
sd_status_t sd_close_sync(sd_file_handle_t handle);

/* Treat error messages */
const char* sd_status_str(sd_status_t s);
#ifdef __cplusplus
}
#endif

#endif  // SD_SERVICE_H