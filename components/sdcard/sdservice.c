#include "sdservice.h"
#include <string.h>
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "cJSON.h"

#include "led.h"
#include "sdcard.h"

/* ====== Config mínima do serviço ====== */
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

/* Logs: 1=descarta se fila cheia; 0=tenta enfileirar por poucos ms */
#ifndef SD_LOG_DROP_ON_FULL
#define SD_LOG_DROP_ON_FULL 1
#endif
#ifndef SD_LOG_ENQUEUE_BLOCK_MS
#define SD_LOG_ENQUEUE_BLOCK_MS 5
#endif

/* ====== Estado interno simples ====== */
typedef enum {
    SD_SVC_STATE_INIT = 0,
    SD_SVC_STATE_READY,
    SD_SVC_STATE_ERROR
} sd_svc_state_t;

/* ====== Tipos de operação ====== */
typedef enum {
    SD_OP_APPEND_LINE = 1,
    SD_OP_WRITE_FILE,
    SD_OP_READ_FILE,     /* deixamos para depois */
    SD_OP_FORMAT_CARD    /* deixamos para depois */
} sd_op_t;

/* ====== Mensagem que viaja na queue ====== */
typedef struct {
    sd_op_t      op;

    const char  *path;

    /* APPEND_LINE */
    const char  *line;

    /* WRITE_FILE */
    const void  *data;
    size_t       len;
    bool         append;

    /* READ_FILE */
    void        *read_buf;
    size_t       read_buf_size;

    /* resposta para operações SÍNCRONAS */
    TaskHandle_t   reply_task;
    sd_response_t *reply_out;
} sd_request_t;


/* ====== Objetos do serviço ====== */
static QueueHandle_t  s_sd_queue = NULL;
static TaskHandle_t   s_sdtask_handle = NULL;
static sd_svc_state_t s_state = SD_SVC_STATE_INIT;

/* =========================================================
 *  Helpers: completar resposta + notificar o chamador
 * ========================================================= */
static inline void sd_complete(const sd_request_t *req, sd_status_t st, size_t bytes)
{
    if (req->reply_out) {
        req->reply_out->status = st;
        req->reply_out->bytes  = bytes;
    }
    if (req->reply_task) {
        /* acorda a task que fez a chamada síncrona */
        xTaskNotifyGive(req->reply_task);
    }
}

/* =========================================================
 *  Wrappers
 *  - APPEND_LINE: abre em "a", escreve string + '\n' se faltar
 *  - WRITE_FILE : abre "w" (ou "a"), escreve 'len' bytes
 * ========================================================= */

static sd_status_t wrap_read_file_sdcard(const char *path,
                                         void *buf,
                                         size_t buf_size,
                                         size_t *bytes_read)
{
    if (!path || !buf || buf_size == 0) {
        return SD_STATUS_ERR_INVALID_ARG;
    }

    char *cbuf = (char *)buf;

    esp_err_t e = sdcard_read_file(path, cbuf, buf_size);
    if (e != ESP_OK) {
        if (bytes_read) *bytes_read = 0;

        if (e == ESP_ERR_INVALID_STATE) {
            return SD_STATUS_ERR_NOT_MOUNTED;  /* ex: cartão não montado */
        } else if (e == ESP_ERR_NO_MEM) {
            return SD_STATUS_ERR_NO_SPACE;     /* buffer muito pequeno, se o driver usar isso */
        } else {
            return SD_STATUS_ERR_IO;           /* erro genérico de I/O */
        }
    }

    /* Se é texto/JSON, podemos medir quantos bytes foram lidos via strlen */
    size_t n = strnlen(cbuf, buf_size);  /* proteção se falhar '\0' */
    if (bytes_read) *bytes_read = n;

    return SD_STATUS_OK;
}


static sd_status_t wrap_append_line_sdcard(const char *path, const char *line, size_t *bytes_written)
{
    if (!path || !line) return SD_STATUS_ERR_INVALID_ARG;

    esp_err_t e = sdcard_write_line(path, line);      // <— usa o teu driver
    if (e != ESP_OK) {
        if (bytes_written) *bytes_written = 0;
        return (e == ESP_ERR_INVALID_STATE) ? SD_STATUS_ERR_NOT_MOUNTED
                                            : SD_STATUS_ERR_IO;
    }

    size_t len = strlen(line);
    size_t wrote = len + ((len == 0 || line[len-1] != '\n') ? 1 : 0);
    if (bytes_written) *bytes_written = wrote;
    return SD_STATUS_OK;
}

static sd_status_t wrap_write_file_sdcard(const char *path, const void *data, size_t len, bool append, size_t *bytes_written)
{
    if (!path || (!data && len > 0)) return SD_STATUS_ERR_INVALID_ARG;

    // sdcard_write_text recebe string terminada em '\0'.
    // Se vais escrever binário, depois criamos outra API; por já, supõe texto.
    esp_err_t e = sdcard_write_text(path, (const char *)data, append);
    if (e != ESP_OK) {
        if (bytes_written) *bytes_written = 0;
        return (e == ESP_ERR_INVALID_STATE) ? SD_STATUS_ERR_NOT_MOUNTED
                                            : SD_STATUS_ERR_IO;
    }
    if (bytes_written) *bytes_written = len;
    return SD_STATUS_OK;
}


/* =========================================================
 *  Loop da task dedicada do SD
 *  - processamento sequencial
 *  - APPEND_LINE (assíncrono)
 *  - WRITE_FILE  (síncrono: devolve resposta)
 * ========================================================= */
static void sdtask(void *arg)
{
    (void)arg;

    /* (Onde normalmente faríamos sdcard_init/mount) */
    if (sdcard_init() == ESP_OK) {
        s_state = SD_SVC_STATE_READY;
    } else {
        s_state = SD_SVC_STATE_ERROR;   // sem cartão: rejeita operações críticas
    }

    sd_request_t req;
    while (1) {
        if (xQueueReceive(s_sd_queue, &req, portMAX_DELAY) != pdTRUE) {
            continue;
        }

        /* Se marcaste estado de erro, poderias rejeitar aqui */
        if (s_state == SD_SVC_STATE_ERROR) {
            if (req.op == SD_OP_WRITE_FILE) {
                sd_complete(&req, SD_STATUS_ERR_NOT_MOUNTED, 0);
            }
            /* logs assíncronos: só ignoramos/contamos falha */
            continue;
        }

        switch (req.op) {
            case SD_OP_APPEND_LINE: {
                set_led_blink_color(255, 255, 0, 100);
                /* Fire-and-forget: tentamos e seguimos; sem notificar ninguém */
                size_t bytes = 0;
                (void)wrap_append_line_sdcard(req.path, req.line, &bytes);
                /* poderias contar erros e, após X falhas, mudar s_state=ERROR */
                set_led_static_color(0, 0, 0);
            } break;

            case SD_OP_WRITE_FILE: {
                set_led_blink_color(255, 255, 0, 100);
                /* BLOQUEADO para o chamador: temos de responder */
                size_t bytes = 0;
                sd_status_t st = wrap_write_file_sdcard(req.path, req.data, req.len, req.append, &bytes);
                sd_complete(&req, st, bytes);
                set_led_static_color(0, 0, 0);
            } break;

            case SD_OP_READ_FILE: {
                set_led_static_color(0, 255, 0);
                size_t bytes = 0;
                sd_status_t st;

                if (s_state == SD_SVC_STATE_ERROR) {
                    st = SD_STATUS_ERR_NOT_MOUNTED;
                    bytes = 0;
                } else {
                    st = wrap_read_file_sdcard(req.path, req.read_buf, req.read_buf_size, &bytes);
                }

                sd_complete(&req, st, bytes);
                set_led_static_color(0, 0, 0);
            } break;

            default:
                break;
        }
    }
}

/* =========================================================
 *  API pública
 * ========================================================= */
esp_err_t sd_service_init(void)
{
    if (s_sd_queue && s_sdtask_handle) return ESP_OK; /* já iniciado */

    s_sd_queue = xQueueCreate(SD_SERVICE_QUEUE_LEN, sizeof(sd_request_t));
    if (!s_sd_queue) return ESP_ERR_NO_MEM;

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
        s_sd_queue = NULL;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

/* ---------- Operação assíncrona ---------- */
esp_err_t sd_log_line_async(const char *path, const char *line)
{
    if (!s_sd_queue || !s_sdtask_handle) return ESP_ERR_INVALID_STATE;
    if (!path || !line) return ESP_ERR_INVALID_ARG;

    sd_request_t req = {
        .op   = SD_OP_APPEND_LINE,
        .path = path,
        .line = line
    };

#if SD_LOG_DROP_ON_FULL
    BaseType_t sent = xQueueSend(s_sd_queue, &req, 0);
#else
    BaseType_t sent = xQueueSend(s_sd_queue, &req, pdMS_TO_TICKS(SD_LOG_ENQUEUE_BLOCK_MS));
#endif
    return (sent == pdTRUE) ? ESP_OK : ESP_ERR_TIMEOUT;
}

/* ---------- Operação síncrona (com resposta) ---------- */
sd_status_t sd_write_file_sync(const char *path,
                               const void *data,
                               size_t len,
                               bool append,
                               TickType_t timeout,
                               sd_response_t *out)
{
    if (!s_sd_queue || !s_sdtask_handle) return SD_STATUS_ERR_INTERNAL;
    if (!path || (!data && len > 0))      return SD_STATUS_ERR_INVALID_ARG;

    /* 1) preparar objeto de resposta (local, se chamador não passou) */
    sd_response_t local_resp = {0};
    sd_response_t *resp = out ? out : &local_resp;

    /* 2) construir a mensagem para a sdtask */
    sd_request_t req = {
        .op        = SD_OP_WRITE_FILE,
        .path      = path,
        .data      = data,
        .len       = len,
        .append    = append,
        .reply_task= xTaskGetCurrentTaskHandle(),
        .reply_out = resp
    };

    /* 3) enfileirar (bloqueamos até caber na fila — é operação crítica) */
    if (xQueueSend(s_sd_queue, &req, portMAX_DELAY) != pdTRUE) {
        return SD_STATUS_ERR_BUSY;
    }

    /* 4) esperar a sdtask concluir e notificar */
    uint32_t taken = ulTaskNotifyTake(pdTRUE, timeout);
    if (taken == 0) {
        /* timeout sem resposta da task */
        resp->status = SD_STATUS_ERR_TIMEOUT;
        resp->bytes  = 0;
        return SD_STATUS_ERR_TIMEOUT;
    }

    /* 5) devolver o status lógico que a sdtask escreveu */
    return resp->status;
}

/* placeholders para futuras operações */
sd_status_t sd_read_file_sync(const char *path,
                              void *buf,
                              size_t buf_size,
                              TickType_t timeout,
                              sd_response_t *out)
{
    if (!s_sd_queue || !s_sdtask_handle) return SD_STATUS_ERR_INTERNAL;
    if (!path || !buf || buf_size == 0)   return SD_STATUS_ERR_INVALID_ARG;

    sd_response_t  local_resp = {0};
    sd_response_t *resp = out ? out : &local_resp;

    sd_request_t req = {
        .op            = SD_OP_READ_FILE,
        .path          = path,
        .read_buf      = buf,
        .read_buf_size = buf_size,
        .reply_task    = xTaskGetCurrentTaskHandle(),
        .reply_out     = resp
    };

    /* Enfileira: leitura de config/dados é crítica, podemos bloquear até caber */
    if (xQueueSend(s_sd_queue, &req, portMAX_DELAY) != pdTRUE) {
        resp->status = SD_STATUS_ERR_BUSY;
        resp->bytes  = 0;
        return resp->status;
    }

    /* Espera a sd_task processar e notificar */
    uint32_t taken = ulTaskNotifyTake(pdTRUE, timeout);
    if (taken == 0) {
        resp->status = SD_STATUS_ERR_TIMEOUT;
        resp->bytes  = 0;
        return resp->status;
    }

    return resp->status;
}

sd_status_t sd_format_sync(TickType_t timeout, sd_response_t *out)
{
    (void)timeout; (void)out;
    return SD_STATUS_ERR_INTERNAL;
}

/**
 * @brief Lê um ficheiro JSON do SD e faz parse em cJSON.
 *
 * @param path       Caminho do ficheiro (ex: "/sdcard/config.json")
 * @param buf        Buffer de trabalho (char[]) fornecido pelo chamador
 * @param buf_size   Tamanho do buffer
 * @param timeout    Timeout da operação de leitura
 * @param out_root   Onde será guardado o ponteiro para o cJSON* (root)
 *
 * @return SD_STATUS_OK se deu certo, outro código em caso de erro
 *
 * Observações:
 *  - O buffer é reutilizável depois; o cJSON faz sua própria alocação interna.
 *  - Lembra de chamar cJSON_Delete(*out_root) quando terminar de usar.
 */
sd_status_t sd_read_json_sync(const char  *path,
                              char        *buf,
                              size_t       buf_size,
                              TickType_t   timeout,
                              cJSON      **out_root)
{
    if (!path || !buf || buf_size == 0 || !out_root) {
        return SD_STATUS_ERR_INVALID_ARG;
    }

    *out_root = NULL;

    sd_response_t resp = {0};
    sd_status_t st = sd_read_file_sync(path,
                                       buf,
                                       buf_size,
                                       timeout,
                                       &resp);
    if (st != SD_STATUS_OK) {
        return st;  // erro de SD (não montado, IO, timeout, etc.)
    }

    if (resp.bytes >= buf_size) {
        return SD_STATUS_ERR_NO_SPACE;
    }

    buf[resp.bytes] = '\0';

    cJSON *root = cJSON_Parse(buf);
    if (!root) {
        return SD_STATUS_ERR_PARSE_JSON;
    }

    *out_root = root;
    return SD_STATUS_OK;
}
