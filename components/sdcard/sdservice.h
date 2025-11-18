#ifndef SD_SERVICE_H
#define SD_SERVICE_H

#include <stddef.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include <stdbool.h>
#include "cJSON.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SD_STATUS_OK = 0,
    SD_STATUS_ERR_NOT_MOUNTED,
    SD_STATUS_ERR_IO,
    SD_STATUS_ERR_TIMEOUT,
    SD_STATUS_ERR_INVALID_ARG,
    SD_STATUS_ERR_BUSY,
    SD_STATUS_ERR_NO_SPACE,
    SD_STATUS_ERR_INTERNAL,
    SD_STATUS_ERR_PARSE_JSON
} sd_status_t;

typedef struct {
    sd_status_t status;
    size_t      bytes;   // lidos/escritos
} sd_response_t;

/* Inicializa fila + task dedicada + sdcard_init() */
esp_err_t sd_service_init(void);

/* Log assíncrono (fire-and-forget) */
esp_err_t sd_log_line_async(const char *path, const char *line);

/* Escrita síncrona em ficheiro (texto) */
sd_status_t sd_write_file_sync(const char *path,
                               const void *data,
                               size_t len,
                               bool append,
                               TickType_t timeout,
                               sd_response_t *out);

/* Leitura síncrona (texto) */
sd_status_t sd_read_file_sync(const char *path,
                              void *buf,
                              size_t buf_size,
                              TickType_t timeout,
                              sd_response_t *out);


/* Leitura síncrona (json) */
sd_status_t sd_read_json_sync(const char  *path,
                              char        *buf,
                              size_t       buf_size,
                              TickType_t   timeout,
                              cJSON      **out_root);

#ifdef __cplusplus
}
#endif

#endif // SD_SERVICE_H
