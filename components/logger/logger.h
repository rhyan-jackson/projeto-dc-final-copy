
#pragma once
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t init_sensor_logger(void);
void term_sensor_logger(void);
void sensor_logger_notify_event(void);

#ifdef __cplusplus
}
#endif