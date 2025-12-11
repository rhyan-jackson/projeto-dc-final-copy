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

/**
 * @brief Opaque handle for file operations.
 *
 * Hides the internal FILE* implementation to abstract the file system layer.
 */
typedef void* sd_file_handle_t;

/**
 * @brief Service-specific status codes.
 *
 * Provides granular error reporting beyond standard esp_err_t.
 */
typedef enum {
    SD_STATUS_OK = 0,          /*!< Operation successful */
    SD_STATUS_ERR_NOT_MOUNTED, /*!< SD card is not mounted or initialized */
    SD_STATUS_ERR_IO,          /*!< Low-level Input/Output error */
    SD_STATUS_ERR_TIMEOUT, /*!< Operation timed out waiting for queue/mutex */
    SD_STATUS_ERR_INVALID_ARG, /*!< Invalid argument passed to function */
    SD_STATUS_ERR_BUSY,        /*!< Resource is busy (mutex/queue full) */
    SD_STATUS_ERR_NO_SPACE, /*!< Disk full (not always detected immediately) */
    SD_STATUS_ERR_INTERNAL, /*!< Internal service error */
    SD_STATUS_ERR_PARSE_JSON,    /*!< JSON parsing failed */
    SD_STATUS_ERR_FILE_NOT_FOUND /*!< File does not exist */
} sd_status_t;

/**
 * @brief Response structure for synchronous operations.
 */
typedef struct {
    sd_status_t status; /*!< Result status code */
    size_t bytes;       /*!< Number of bytes processed (read/written) */
} sd_response_t;

/* --- Init --- */

/**
 * @brief Initializes the SD Card Service.
 *
 * Creates the background task, the command queue, and the synchronization
 * mutex. This must be called before any other function in this service.
 *
 * @return esp_err_t ESP_OK on success, ESP_FAIL or ESP_ERR_NO_MEM on failure.
 */
esp_err_t sd_service_init(void);

/* --- Queue-based Operations (Async/Sync Writes) --- */

/**
 * @brief Queue a log line to be written asynchronously.
 *
 * Adds the operation to the queue and returns immediately (unless queue is
 * full). The background task handles the actual file I/O sequentially.
 *
 * @param[in] path File path (e.g., "/sdcard/log.txt").
 * @param[in] line The text line to append.
 * @return ESP_OK if queued, ESP_ERR_TIMEOUT if queue is full (and drop is
 * disabled), or ESP_ERR_INVALID_STATE.
 */
esp_err_t sd_log_line_async(const char* path, const char* line);

/**
 * @brief Write data to a file synchronously.
 *
 * Blocks the calling task until the SD task has processed the request.
 *
 * @param[in] path    File path.
 * @param[in] data    Pointer to the data to write.
 * @param[in] len     Length of data in bytes.
 * @param[in] append  If true, appends to file. If false, overwrites.
 * @param[in] timeout Maximum time to wait for completion.
 * @param[out] out    Pointer to store the result (status and bytes written).
 * Can be NULL.
 * @return SD_STATUS_OK on success, or error code.
 */
sd_status_t sd_write_file_sync(const char* path,
                               const void* data,
                               size_t len,
                               bool append,
                               TickType_t timeout,
                               sd_response_t* out);

/**
 * @brief Read a file and parse it as JSON synchronously.
 *
 * Reads the entire file into the provided buffer, then attempts to parse it
 * using cJSON.
 *
 * @note The caller is responsible for freeing the `out_root` cJSON object using
 * `cJSON_Delete()`.
 *
 * @param[in]  path      File path to read.
 * @param[in]  buf       Temporary buffer to store file contents before parsing.
 * @param[in]  buf_size  Size of the temporary buffer.
 * @param[in]  timeout   Maximum time to wait for the read operation.
 * @param[out] out_root  Pointer to a cJSON* pointer. Will point to the parsed
 * object on success.
 * @return SD_STATUS_OK on success, SD_STATUS_ERR_PARSE_JSON if invalid JSON.
 */
sd_status_t sd_read_json_sync(const char* path,
                              char* buf,
                              size_t buf_size,
                              TickType_t timeout,
                              cJSON** out_root);

/* --- Direct Streaming Operations (Mutex Protected) --- */

/**
 * @brief Open a file for direct streaming (read).
 *
 * Acquires the service mutex to ensure thread safety against the background
 * task.
 *
 * @param[in]  path       File path.
 * @param[out] handle_out Pointer to store the resulting file handle.
 * @return SD_STATUS_OK on success.
 */
sd_status_t sd_open_read_sync(const char* path, sd_file_handle_t* handle_out);

/**
 * @brief Read a chunk of data from an open file handle.
 *
 * @param[in]  handle         The open file handle.
 * @param[out] buf            Destination buffer.
 * @param[in]  max_len        Maximum bytes to read.
 * @param[out] bytes_read_out Pointer to store the actual number of bytes read.
 * @return SD_STATUS_OK on success.
 */
sd_status_t sd_read_chunk_sync(sd_file_handle_t handle,
                               void* buf,
                               size_t max_len,
                               size_t* bytes_read_out);

/**
 * @brief Close an open file handle.
 *
 * Releases the file resource and the service mutex.
 *
 * @param[in] handle The file handle to close.
 * @return SD_STATUS_OK on success.
 */
sd_status_t sd_close_sync(sd_file_handle_t handle);

/* Error handling helpers */

/**
 * @brief Convert a status code to a string representation.
 * @param[in] s The status code.
 * @return String description of the error (e.g., "IO_ERROR").
 */
const char* sd_status_str(sd_status_t s);

/**
 * @brief Delete a file synchronously.
 *
 * Blocks the calling task until the file is deleted by the SD task.
 *
 * @param[in] path Full path of the file to delete.
 * @return SD_STATUS_OK on success, SD_STATUS_ERR_FILE_NOT_FOUND or IO error
 * otherwise.
 */
sd_status_t sd_delete_file_sync(const char* path);

#ifdef __cplusplus
}
#endif

#endif  // SD_SERVICE_H