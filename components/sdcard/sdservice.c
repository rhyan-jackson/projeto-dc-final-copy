#include "sdservice.h"
#include <string.h>
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "cJSON.h"

#include "led.h"
#include "sdcard.h"

/* ====== Configuration ====== */
#ifndef SD_SERVICE_QUEUE_LEN
#define SD_SERVICE_QUEUE_LEN 32
#endif
#ifndef SD_SERVICE_TASK_STACK
#define SD_SERVICE_TASK_STACK 4096
#endif
#ifndef SD_SERVICE_TASK_PRIO
#define SD_SERVICE_TASK_PRIO  (tskIDLE_PRIORITY + 2)
#endif
#ifndef SD_SERVICE_TASK_NAME
#define SD_SERVICE_TASK_NAME  "sdtask"
#endif

/* Logs: 1=drop if full; 0=block briefly */
#ifndef SD_LOG_DROP_ON_FULL
#define SD_LOG_DROP_ON_FULL 1
#endif
#ifndef SD_LOG_ENQUEUE_BLOCK_MS
#define SD_LOG_ENQUEUE_BLOCK_MS 5
#endif

/* ====== Internal State ====== */
typedef enum {
    SD_SVC_STATE_INIT = 0,
    SD_SVC_STATE_READY,
    SD_SVC_STATE_ERROR
} sd_svc_state_t;

typedef enum {
    SD_OP_APPEND_LINE = 1,
    SD_OP_WRITE_FILE,
    SD_OP_READ_FILE_FULL 
} sd_op_t;

typedef struct {
    sd_op_t      op;
    const char  *path;

    /* APPEND_LINE */
    const char  *line;

    /* WRITE_FILE */
    const void  *data;
    size_t       len;
    bool         append;

    /* READ_FILE_FULL */
    void        *read_buf;
    size_t       read_buf_size;

    /* Sync response */
    TaskHandle_t   reply_task;
    sd_response_t *reply_out;
} sd_request_t;

/* Service Objects */
static QueueHandle_t     s_sd_queue = NULL;
static TaskHandle_t      s_sdtask_handle = NULL;
static SemaphoreHandle_t s_sd_mutex = NULL;     // Guards SD access
static sd_svc_state_t    s_state = SD_SVC_STATE_INIT;

/* =========================================================
 * External Helpers
 * ========================================================= */
const char* sd_status_str(sd_status_t s)
{
    switch (s) {
        case SD_STATUS_OK:              return "OK";
        case SD_STATUS_ERR_NOT_MOUNTED: return "NOT_MOUNTED";
        case SD_STATUS_ERR_IO:          return "IO";
        case SD_STATUS_ERR_TIMEOUT:     return "TIMEOUT";
        case SD_STATUS_ERR_INVALID_ARG: return "INVALID_ARG";
        case SD_STATUS_ERR_BUSY:        return "BUSY";
        case SD_STATUS_ERR_NO_SPACE:    return "NO_SPACE";
        case SD_STATUS_ERR_INTERNAL:    return "INTERNAL";
        case SD_STATUS_ERR_PARSE_JSON:  return "PARSE_JSON";
        default:                        return "UNKNOWN";
    }
}

/* =========================================================
 * Internal Helpers
 * ========================================================= */
static inline void sd_complete(const sd_request_t *req, sd_status_t st, size_t bytes)
{
    if (req->reply_out) {
        req->reply_out->status = st;
        req->reply_out->bytes  = bytes;
    }
    if (req->reply_task) {
        xTaskNotifyGive(req->reply_task);
    }
}

static sd_status_t wrap_read_file_full(const char *path, void *buf, size_t buf_size, size_t *bytes_read)
{
    if (!path || !buf || buf_size == 0) return SD_STATUS_ERR_INVALID_ARG;
    
    // Uses the sdcard.c API which does internal fopen/fread
    esp_err_t e = sdcard_read_file(path, (char*)buf, buf_size);
    
    if (e != ESP_OK) {
        if (bytes_read) *bytes_read = 0;
        return (e == ESP_ERR_INVALID_STATE) ? SD_STATUS_ERR_NOT_MOUNTED : SD_STATUS_ERR_IO;
    }
    if (bytes_read) *bytes_read = strlen((char*)buf);
    return SD_STATUS_OK;
}

static sd_status_t wrap_append_line(const char *path, const char *line, size_t *bytes_written)
{
    if (!path || !line) return SD_STATUS_ERR_INVALID_ARG;

    esp_err_t e = sdcard_write_line(path, line);
    if (e != ESP_OK) {
        if (bytes_written) *bytes_written = 0;
        return (e == ESP_ERR_INVALID_STATE) ? SD_STATUS_ERR_NOT_MOUNTED : SD_STATUS_ERR_IO;
    }
    // Estimate bytes written (line + \n)
    size_t len = strlen(line);
    if (bytes_written) *bytes_written = len + 1;
    return SD_STATUS_OK;
}

static sd_status_t wrap_write_file(const char *path, const void *data, size_t len, bool append, size_t *bytes_written)
{
    if (!path || (!data && len > 0)) return SD_STATUS_ERR_INVALID_ARG;

    // Assuming text for now based on sdcard.h API
    esp_err_t e = sdcard_write_text(path, (const char *)data, append);
    if (e != ESP_OK) {
        if (bytes_written) *bytes_written = 0;
        return (e == ESP_ERR_INVALID_STATE) ? SD_STATUS_ERR_NOT_MOUNTED : SD_STATUS_ERR_IO;
    }
    if (bytes_written) *bytes_written = len;
    return SD_STATUS_OK;
}

/* =========================================================
 * Main Task (Queue Consumer)
 * ========================================================= */
static void sdtask(void *arg)
{
    (void)arg;

    // Initial setup guarded by logic flow (task starts alone)
    if (sdcard_init() == ESP_OK) {
        s_state = SD_SVC_STATE_READY;
    } else {
        s_state = SD_SVC_STATE_ERROR;
    }

    sd_request_t req;
    while (1) {
        // Wait for requests
        if (xQueueReceive(s_sd_queue, &req, portMAX_DELAY) != pdTRUE) {
            continue;
        }

        /* --- CRITICAL SECTION START --- */
        // Take mutex to ensure exclusive access vs Streaming readers
        xSemaphoreTake(s_sd_mutex, portMAX_DELAY);

        if (s_state == SD_SVC_STATE_ERROR) {
            // Fail all sync requests if SD is broken
            if (req.op == SD_OP_WRITE_FILE || req.op == SD_OP_READ_FILE_FULL) {
                sd_complete(&req, SD_STATUS_ERR_NOT_MOUNTED, 0);
            }
        } else {
            switch (req.op) {
                case SD_OP_APPEND_LINE: {
                    size_t bytes = 0;
                    wrap_append_line(req.path, req.line, &bytes);
                } break;

                case SD_OP_WRITE_FILE: {
                    size_t bytes = 0;
                    sd_status_t st = wrap_write_file(req.path, req.data, req.len, req.append, &bytes);
                    sd_complete(&req, st, bytes);
                } break;

                case SD_OP_READ_FILE_FULL: {
                    size_t bytes = 0;
                    sd_status_t st = wrap_read_file_full(req.path, req.read_buf, req.read_buf_size, &bytes);
                    sd_complete(&req, st, bytes);
                } break;

                default: break;
            }
        }

        xSemaphoreGive(s_sd_mutex);
        /* --- CRITICAL SECTION END --- */
    }
}

/* =========================================================
 * Init API
 * ========================================================= */
esp_err_t sd_service_init(void)
{
    if (s_sd_queue && s_sdtask_handle) return ESP_OK;

    s_sd_queue = xQueueCreate(SD_SERVICE_QUEUE_LEN, sizeof(sd_request_t));
    s_sd_mutex = xSemaphoreCreateMutex();

    if (!s_sd_queue || !s_sd_mutex) return ESP_ERR_NO_MEM;

    BaseType_t ok = xTaskCreatePinnedToCore(
        sdtask,
        SD_SERVICE_TASK_NAME,
        SD_SERVICE_TASK_STACK,
        NULL,
        SD_SERVICE_TASK_PRIO,
        &s_sdtask_handle,
        tskNO_AFFINITY
    );

    if (ok != pdPASS) {
        vQueueDelete(s_sd_queue);
        vSemaphoreDelete(s_sd_mutex);
        s_sd_queue = NULL;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

/* =========================================================
 * Queue-based API
 * ========================================================= */
esp_err_t sd_log_line_async(const char *path, const char *line)
{
    if (!s_sd_queue) return ESP_ERR_INVALID_STATE;
    if (!path || !line) return ESP_ERR_INVALID_ARG;

    sd_request_t req = { .op = SD_OP_APPEND_LINE, .path = path, .line = line };

#if SD_LOG_DROP_ON_FULL
    BaseType_t sent = xQueueSend(s_sd_queue, &req, 0);
#else
    BaseType_t sent = xQueueSend(s_sd_queue, &req, pdMS_TO_TICKS(SD_LOG_ENQUEUE_BLOCK_MS));
#endif
    return (sent == pdTRUE) ? ESP_OK : ESP_ERR_TIMEOUT;
}

sd_status_t sd_write_file_sync(const char *path, const void *data, size_t len, bool append, TickType_t timeout, sd_response_t *out)
{
    if (!s_sd_queue) return SD_STATUS_ERR_INTERNAL;
    
    sd_response_t local_resp = {0};
    sd_response_t *resp = out ? out : &local_resp;

    sd_request_t req = {
        .op = SD_OP_WRITE_FILE,
        .path = path,
        .data = data,
        .len = len,
        .append = append,
        .reply_task = xTaskGetCurrentTaskHandle(),
        .reply_out = resp
    };

    if (xQueueSend(s_sd_queue, &req, portMAX_DELAY) != pdTRUE) {
        return SD_STATUS_ERR_BUSY;
    }

    if (ulTaskNotifyTake(pdTRUE, timeout) == 0) {
        return SD_STATUS_ERR_TIMEOUT;
    }

    return resp->status;
}

/* Legacy full read (wraps generic request) */
static sd_status_t sd_read_file_sync_full(const char *path, void *buf, size_t buf_size, TickType_t timeout, sd_response_t *out)
{
    if (!s_sd_queue) return SD_STATUS_ERR_INTERNAL;

    sd_response_t local_resp = {0};
    sd_response_t *resp = out ? out : &local_resp;

    sd_request_t req = {
        .op = SD_OP_READ_FILE_FULL,
        .path = path,
        .read_buf = buf,
        .read_buf_size = buf_size,
        .reply_task = xTaskGetCurrentTaskHandle(),
        .reply_out = resp
    };

    if (xQueueSend(s_sd_queue, &req, portMAX_DELAY) != pdTRUE) return SD_STATUS_ERR_BUSY;
    if (ulTaskNotifyTake(pdTRUE, timeout) == 0) return SD_STATUS_ERR_TIMEOUT;

    return resp->status;
}

sd_status_t sd_read_json_sync(const char *path, char *buf, size_t buf_size, TickType_t timeout, cJSON **out_root)
{
    if (!out_root) return SD_STATUS_ERR_INVALID_ARG;
    *out_root = NULL;

    sd_response_t resp = {0};
    sd_status_t st = sd_read_file_sync_full(path, buf, buf_size, timeout, &resp);
    
    if (st != SD_STATUS_OK) return st;
    if (resp.bytes >= buf_size) return SD_STATUS_ERR_NO_SPACE;

    buf[resp.bytes] = '\0';
    cJSON *root = cJSON_Parse(buf);
    if (!root) return SD_STATUS_ERR_PARSE_JSON;

    *out_root = root;
    return SD_STATUS_OK;
}

/* =========================================================
 * Streaming API (Direct Access with Mutex)
 * ========================================================= */

sd_status_t sd_open_read_sync(const char *path, sd_file_handle_t *handle_out)
{
    if (!path || !handle_out) return SD_STATUS_ERR_INVALID_ARG;
    if (!s_sd_mutex) return SD_STATUS_ERR_INTERNAL;

    // Briefly take mutex to check state safely
    if (xSemaphoreTake(s_sd_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        return SD_STATUS_ERR_BUSY;
    }

    if (s_state != SD_SVC_STATE_READY) {
        xSemaphoreGive(s_sd_mutex);
        return SD_STATUS_ERR_NOT_MOUNTED;
    }

    // fopen accesses VFS, which is generally thread-safe, 
    // but we protect the "SD Mounted" state logic here.
    FILE *f = fopen(path, "rb");
    
    xSemaphoreGive(s_sd_mutex);

    if (!f) return SD_STATUS_ERR_IO;

    *handle_out = (sd_file_handle_t)f;
    return SD_STATUS_OK;
}

sd_status_t sd_read_chunk_sync(sd_file_handle_t handle, void *buf, size_t max_len, size_t *bytes_read_out)
{
    if (!handle || !buf || !bytes_read_out) return SD_STATUS_ERR_INVALID_ARG;
    if (!s_sd_mutex) return SD_STATUS_ERR_INTERNAL;

    // Take Mutex to interleave with Queue operations
    if (xSemaphoreTake(s_sd_mutex, pdMS_TO_TICKS(500)) != pdTRUE) {
        return SD_STATUS_ERR_BUSY;
    }

    FILE *f = (FILE*)handle;
    size_t read = fread(buf, 1, max_len, f);
    *bytes_read_out = read;

    xSemaphoreGive(s_sd_mutex);

    return SD_STATUS_OK;
}

sd_status_t sd_close_sync(sd_file_handle_t handle)
{
    if (!handle) return SD_STATUS_ERR_INVALID_ARG;

    // Protecting close ensures we don't close while someone else 
    // assumes valid state (though less critical than read)
    if (s_sd_mutex) xSemaphoreTake(s_sd_mutex, portMAX_DELAY);

    FILE *f = (FILE*)handle;
    fclose(f);

    if (s_sd_mutex) xSemaphoreGive(s_sd_mutex);
    return SD_STATUS_OK;
}