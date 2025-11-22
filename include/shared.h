#ifndef SHARED_H
#define SHARED_H

#include <stdbool.h>

// Apenas a "forma" dos dados
typedef struct {
    int temperature;
    int humidity;
    int sensor_period;
    bool engine_on;
    char status_msg[64];
} global_data_t;

#endif