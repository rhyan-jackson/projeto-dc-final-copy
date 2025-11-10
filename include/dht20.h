#pragma once
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t dht20_init_auto(void);              // inicializa I2C + sensor automaticamente
esp_err_t dht20_read_auto(float *temperature_c, float *humidity_percent); // lê valores

#ifdef __cplusplus
}
#endif