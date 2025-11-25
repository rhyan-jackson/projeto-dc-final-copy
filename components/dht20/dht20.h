#pragma once
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t dht20_init(void);              // inicializa I2C + sensor automaticamente
esp_err_t dht20_read(float *temperature_c, float *humidity_percent); // lê valores

#ifdef __cplusplus
}
#endif