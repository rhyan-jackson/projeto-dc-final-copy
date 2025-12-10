#include "sdservice.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"  // ADICIONADO
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "led.h"  // ADICIONADO
#include "sdcard.h"
#include "shared.h"  // ADICIONADO

static const char* TAG = "sdservice";

extern volatile global_data_t global_data;  // ADICIONADO

/* ====== Configuration ====== */
#ifndef SD_SERVICE_QUEUE_LEN
#define SD_SERVICE_QUEUE_LEN 32
#endif
#ifndef SD_SERVICE_TASK_STACK
#define SD_SERVICE_TASK_STACK 4096
#endif
#ifndef SD_SERVICE_TASK_PRIO
#define SD_SERVICE_TASK_PRIO (tskIDLE_PRIORITY + 2)
#endif
#ifndef SD_SERVICE_TASK_NAME
#define SD_SERVICE_TASK_NAME "sdtask"
#endif

/* Logs: 1=drop if full; 0=block briefly */
#ifndef SD_LOG_DROP_ON_FULL
#define SD_LOG_DROP_ON_FULL 1
#endif
#ifndef SD_LOG_ENQUEUE_BLOCK_MS
#define SD_LOG_ENQUEUE_BLOCK_MS 5
#endif

/* ====== Internal Types ====== */
typedef enum {
    SD_SVC_STATE_INIT = 0,
    SD_SVC_STATE_READY,
    SD_SVC_STATE_ERROR
} sd_svc_state_t;

typedef enum {
    SD_OP_APPEND_LINE = 1,
    SD_OP_WRITE_FILE,
    SD_OP_READ_FILE_FULL,
    SD_OP_DELETE_FILE
} sd_op_t;

typedef struct {
    sd_op_t op;
    const char* path;
    const char* line;
    const void* data;
    size_t len;
    bool append;
    void* read_buf;
    size_t read_buf_size;

    // Sync Mechanism
    TaskHandle_t reply_task;
    sd_response_t* reply_out;
} sd_request_t;

/* Service Objects */
static QueueHandle_t s_sd_queue = NULL;
static TaskHandle_t s_sdtask_handle = NULL;
static SemaphoreHandle_t s_sd_mutex = NULL;
static volatile sd_svc_state_t s_state = SD_SVC_STATE_INIT;

static volatile uint32_t s_drop_count = 0;

/* =========================================================
 * Helpers
 * ========================================================= */

// --- NOVO: CONTA LINHAS LOG ---
static uint32_t count_log_lines(const char* path) {
    FILE* f = fopen(path, "r");
    if (!f) return 0;
    uint32_t lines = 0;
    char buf[128];
    while (fgets(buf, sizeof(buf), f)) lines++;
    fclose(f);
    return lines;
}

// --- NOVO: ATUALIZA ESPAÇO ---
static void update_sd_global_info(void) {
    uint64_t total = 0, free = 0;
    if (esp_vfs_fat_info("/sdcard", &total, &free) == ESP_OK) {
        global_data.sd_total_mb = (float)total / (1024.0 * 1024.0);
        global_data.sd_free_mb = (float)free / (1024.0 * 1024.0);
        global_data.sd_mounted = true;
    } else {
        global_data.sd_mounted = false;
    }
}

const char* sd_status_str(sd_status_t s) {
    switch (s) {
        case SD_STATUS_OK:
            return "OK";
        case SD_STATUS_ERR_NOT_MOUNTED:
            return "NOT_MOUNTED";
        case SD_STATUS_ERR_IO:
            return "IO_ERROR";
        case SD_STATUS_ERR_TIMEOUT:
            return "TIMEOUT";
        case SD_STATUS_ERR_INVALID_ARG:
            return "INVALID_ARG";
        case SD_STATUS_ERR_BUSY:
            return "BUSY";
        case SD_STATUS_ERR_NO_SPACE:
            return "NO_SPACE";
        case SD_STATUS_ERR_INTERNAL:
            return "INTERNAL";
        case SD_STATUS_ERR_PARSE_JSON:
            return "PARSE_JSON";
        case SD_STATUS_ERR_FILE_NOT_FOUND:
            return "FILE_NOT_FOUND";
        default:
            return "UNKNOWN";
    }
}

static void sd_complete(const sd_request_t* req, sd_status_t st, size_t bytes) {
    if (req->reply_out) {
        req->reply_out->status = st;
        req->reply_out->bytes = bytes;
    }
    if (req->reply_task) {
        xTaskNotifyGive(req->reply_task);
    }
}

static void set_global_log_mute(bool mute) {
    if (mute) {
        esp_log_level_set("*", ESP_LOG_NONE);
    } else {
        esp_log_level_set("*", ESP_LOG_INFO);
    }
}

/* =========================================================
 * Wrappers
 * ========================================================= */
static sd_status_t wrap_append_line(const char* path, const char* line) {
    esp_err_t e = sdcard_write_line(path, line);
    if (e == ESP_OK) return SD_STATUS_OK;
    return (e == ESP_ERR_INVALID_STATE) ? SD_STATUS_ERR_NOT_MOUNTED
                                        : SD_STATUS_ERR_IO;
}

static sd_status_t wrap_write_file(const char* path,
                                   const void* data,
                                   bool append) {
    esp_err_t e = sdcard_write_text(path, (const char*)data, append);
    if (e == ESP_OK) return SD_STATUS_OK;
    return (e == ESP_ERR_INVALID_STATE) ? SD_STATUS_ERR_NOT_MOUNTED
                                        : SD_STATUS_ERR_IO;
}

static sd_status_t wrap_read_file(const char* path,
                                  void* buf,
                                  size_t size,
                                  size_t* read_len) {
    esp_err_t e = sdcard_read_file(path, (char*)buf, size);
    if (e == ESP_OK) {
        *read_len = strlen((char*)buf);
        return SD_STATUS_OK;
    }
    *read_len = 0;
    if (e == ESP_ERR_INVALID_STATE) return SD_STATUS_ERR_NOT_MOUNTED;
    if (e == ESP_ERR_NOT_FOUND) return SD_STATUS_ERR_FILE_NOT_FOUND;
    return SD_STATUS_ERR_IO;
}

static sd_status_t wrap_delete_file(const char* path) {
    esp_err_t e = sdcard_delete_file(path);
    if (e == ESP_OK) return SD_STATUS_OK;
    if (e == ESP_ERR_NOT_FOUND) return SD_STATUS_ERR_FILE_NOT_FOUND;
    if (e == ESP_ERR_INVALID_STATE) return SD_STATUS_ERR_NOT_MOUNTED;
    return SD_STATUS_ERR_IO;
}

/* =========================================================
 * Main Logic
 * ========================================================= */

static void sdtask(void* arg) {
    (void)arg;
    sd_request_t req;
    sd_request_t temp_req;

    xSemaphoreTake(s_sd_mutex, portMAX_DELAY);

    ESP_LOGI(TAG, "Task SD iniciada. Tentando montagem inicial...");

    esp_err_t init_res = sdcard_init();

    if (init_res == ESP_OK) {
        ESP_LOGI(TAG, "Montagem inicial: SUCESSO.");
        s_state = SD_SVC_STATE_READY;
        led_report_state(LED_STATE_NORMAL);  // LED
        update_sd_global_info();             // GLOBAL
        global_data.sd_log_entries =
            count_log_lines("/sdcard/sensor.log");  // CONTA
    } else {
        ESP_LOGE(TAG,
                 "Montagem inicial: FALHA (%s). Loop de recuperacao.",
                 esp_err_to_name(init_res));
        s_state = SD_SVC_STATE_ERROR;
        led_report_state(LED_STATE_ERROR);  // LED
        global_data.sd_mounted = false;     // GLOBAL
    }

    xSemaphoreGive(s_sd_mutex);

    while (1) {
        // --- FASE 1: RECOVERY ---
        if (s_state == SD_SVC_STATE_ERROR) {
            vTaskDelay(pdMS_TO_TICKS(2000));

            xSemaphoreTake(s_sd_mutex, portMAX_DELAY);

            // set_global_log_mute(true);
            esp_err_t rec_res = sdcard_init();
            // set_global_log_mute(false);

            if (rec_res == ESP_OK) {
                ESP_LOGI(TAG, "SD Card Recuperado. Processando fila.");
                s_state = SD_SVC_STATE_READY;
                led_report_state(LED_STATE_NORMAL);  // LED
                update_sd_global_info();             // GLOBAL
                global_data.sd_log_entries =
                    count_log_lines("/sdcard/sensor.log");
            } else {
                led_report_state(LED_STATE_ERROR);  // LED
                global_data.sd_mounted = false;
            }

            xSemaphoreGive(s_sd_mutex);
            if (s_state == SD_SVC_STATE_ERROR) continue;
        }

        // --- FASE 2: PEEK & PROCESS ---
        if (xQueuePeek(s_sd_queue, &req, portMAX_DELAY) != pdTRUE) {
            continue;
        }

        xSemaphoreTake(s_sd_mutex, portMAX_DELAY);

        sd_status_t op_status = SD_STATUS_OK;
        size_t bytes_processed = 0;

        switch (req.op) {
            case SD_OP_APPEND_LINE:
                op_status = wrap_append_line(req.path, req.line);
                // NOVO: Conta linhas
                if (op_status == SD_STATUS_OK &&
                    strstr(req.path, "sensor.log")) {
                    global_data.sd_log_entries++;
                }
                break;
            case SD_OP_WRITE_FILE:
                op_status = wrap_write_file(req.path, req.data, req.append);
                if (op_status == SD_STATUS_OK) bytes_processed = req.len;
                break;
            case SD_OP_READ_FILE_FULL:
                op_status = wrap_read_file(req.path,
                                           req.read_buf,
                                           req.read_buf_size,
                                           &bytes_processed);
                break;
            case SD_OP_DELETE_FILE:
                op_status = wrap_delete_file(req.path);
                break;
            default:
                op_status = SD_STATUS_ERR_INVALID_ARG;
                break;
        }

        /* --- FASE 3: COMPLETE --- */
        bool is_critical_error = (op_status == SD_STATUS_ERR_IO ||
                                  op_status == SD_STATUS_ERR_NOT_MOUNTED);
        bool is_sync_req = (req.reply_task != NULL);

        if (is_critical_error) {
            ESP_LOGE(TAG, "Falha IO (SD Removido). Pausando fila.");
            sdcard_deinit();
            s_state = SD_SVC_STATE_ERROR;
            led_report_state(LED_STATE_ERROR);  // LED
            global_data.sd_mounted = false;     // GLOBAL

            if (is_sync_req) {
                xQueueReceive(s_sd_queue, &temp_req, 0);
                sd_complete(&req, op_status, 0);
            }
        } else {
            xQueueReceive(s_sd_queue, &temp_req, 0);
            if (is_sync_req) sd_complete(&req, op_status, bytes_processed);
        }

        xSemaphoreGive(s_sd_mutex);
    }
}

/* =========================================================
 * API
 * ========================================================= */

esp_err_t sd_service_init(void) {
    if (s_sd_queue && s_sdtask_handle) return ESP_OK;

    s_sd_queue = xQueueCreate(SD_SERVICE_QUEUE_LEN, sizeof(sd_request_t));
    s_sd_mutex = xSemaphoreCreateMutex();

    if (!s_sd_queue || !s_sd_mutex) return ESP_ERR_NO_MEM;

    BaseType_t ok = xTaskCreatePinnedToCore(sdtask,
                                            SD_SERVICE_TASK_NAME,
                                            SD_SERVICE_TASK_STACK,
                                            NULL,
                                            SD_SERVICE_TASK_PRIO,
                                            &s_sdtask_handle,
                                            tskNO_AFFINITY);

    return (ok == pdPASS) ? ESP_OK : ESP_FAIL;
}

esp_err_t sd_log_line_async(const char* path, const char* line) {
    if (!s_sd_queue) return ESP_ERR_INVALID_STATE;

    sd_request_t req = {.op = SD_OP_APPEND_LINE,
                        .path = path,
                        .line = line,
                        .reply_task = NULL};

#if SD_LOG_DROP_ON_FULL
    BaseType_t sent = xQueueSend(s_sd_queue, &req, 0);
#else
    BaseType_t sent =
        xQueueSend(s_sd_queue, &req, pdMS_TO_TICKS(SD_LOG_ENQUEUE_BLOCK_MS));
#endif

    // --- LOGICA DE DETEÇÃO DE PERDA ---
    if (sent != pdTRUE) {
        s_drop_count++;

        // Loga apenas na 1ª vez, e depois a cada 10 perdas para não inundar o
        // terminal
        if (s_drop_count == 1 || s_drop_count % 10 == 0) {
            ESP_LOGW(TAG,
                     "QUEUE CHEIA! Dados descartados. Total perdidos: %lu "
                     "(Path: %s)",
                     (unsigned long)s_drop_count,
                     path);
        }

        return ESP_ERR_TIMEOUT;
    }

    return ESP_OK;
}

sd_status_t sd_write_file_sync(const char* path,
                               const void* data,
                               size_t len,
                               bool append,
                               TickType_t timeout,
                               sd_response_t* out) {
    if (!s_sd_queue) return SD_STATUS_ERR_INTERNAL;
    if (s_state == SD_SVC_STATE_ERROR) return SD_STATUS_ERR_NOT_MOUNTED;

    sd_response_t local_resp = {0};
    sd_response_t* resp = out ? out : &local_resp;

    sd_request_t req = {.op = SD_OP_WRITE_FILE,
                        .path = path,
                        .data = data,
                        .len = len,
                        .append = append,
                        .reply_task = xTaskGetCurrentTaskHandle(),
                        .reply_out = resp};

    if (xQueueSend(s_sd_queue, &req, portMAX_DELAY) != pdTRUE)
        return SD_STATUS_ERR_BUSY;

    if (ulTaskNotifyTake(pdTRUE, portMAX_DELAY) == 0) {
        return SD_STATUS_ERR_TIMEOUT;
    }

    return resp->status;
}

sd_status_t sd_read_json_sync(const char* path,
                              char* buf,
                              size_t buf_size,
                              TickType_t timeout,
                              cJSON** out_root) {
    if (!out_root) return SD_STATUS_ERR_INVALID_ARG;
    *out_root = NULL;

    sd_response_t resp = {0};
    sd_request_t req = {.op = SD_OP_READ_FILE_FULL,
                        .path = path,
                        .read_buf = buf,
                        .read_buf_size = buf_size,
                        .reply_task = xTaskGetCurrentTaskHandle(),
                        .reply_out = &resp};

    if (xQueueSend(s_sd_queue, &req, portMAX_DELAY) != pdTRUE)
        return SD_STATUS_ERR_BUSY;

    if (ulTaskNotifyTake(pdTRUE, portMAX_DELAY) == 0)
        return SD_STATUS_ERR_TIMEOUT;

    if (resp.status != SD_STATUS_OK) return resp.status;

    cJSON* root = cJSON_Parse(buf);
    if (!root) return SD_STATUS_ERR_PARSE_JSON;

    *out_root = root;
    return SD_STATUS_OK;
}

/* =========================================================
 * Streaming API
 * ========================================================= */

sd_status_t sd_open_read_sync(const char* path, sd_file_handle_t* handle_out) {
    if (!path || !handle_out || !s_sd_mutex) return SD_STATUS_ERR_INVALID_ARG;

    if (s_state == SD_SVC_STATE_ERROR) return SD_STATUS_ERR_NOT_MOUNTED;

    if (xSemaphoreTake(s_sd_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        return SD_STATUS_ERR_BUSY;
    }

    FILE* f = fopen(path, "rb");
    xSemaphoreGive(s_sd_mutex);

    if (!f) {
        if (errno == ENOENT) {
            return SD_STATUS_ERR_FILE_NOT_FOUND;
        }
        return SD_STATUS_ERR_IO;
    }

    *handle_out = (sd_file_handle_t)f;
    return SD_STATUS_OK;
}

sd_status_t sd_read_chunk_sync(sd_file_handle_t handle,
                               void* buf,
                               size_t max_len,
                               size_t* bytes_read_out) {
    if (!handle || !buf || !bytes_read_out) return SD_STATUS_ERR_INVALID_ARG;

    if (xSemaphoreTake(s_sd_mutex, pdMS_TO_TICKS(500)) != pdTRUE)
        return SD_STATUS_ERR_BUSY;

    FILE* f = (FILE*)handle;
    size_t read = fread(buf, 1, max_len, f);
    *bytes_read_out = read;

    xSemaphoreGive(s_sd_mutex);
    return SD_STATUS_OK;
}

sd_status_t sd_close_sync(sd_file_handle_t handle) {
    if (!handle) return SD_STATUS_ERR_INVALID_ARG;

    if (s_sd_mutex) xSemaphoreTake(s_sd_mutex, portMAX_DELAY);
    fclose((FILE*)handle);
    if (s_sd_mutex) xSemaphoreGive(s_sd_mutex);

    return SD_STATUS_OK;
}

sd_status_t sd_delete_file_sync(const char* path) {
    if (!s_sd_queue) return SD_STATUS_ERR_INTERNAL;
    if (s_state == SD_SVC_STATE_ERROR) return SD_STATUS_ERR_NOT_MOUNTED;

    sd_response_t resp = {0};
    
    // Prepara a requisição
    sd_request_t req = {
        .op = SD_OP_DELETE_FILE,
        .path = path,
        .reply_task = xTaskGetCurrentTaskHandle(), // Importante para Sync
        .reply_out = &resp
    };

    // Envia para a fila
    if (xQueueSend(s_sd_queue, &req, portMAX_DELAY) != pdTRUE) {
        return SD_STATUS_ERR_BUSY;
    }

    // Espera a task do SD processar e avisar
    if (ulTaskNotifyTake(pdTRUE, portMAX_DELAY) == 0) {
        return SD_STATUS_ERR_TIMEOUT;
    }

    return resp.status;
}