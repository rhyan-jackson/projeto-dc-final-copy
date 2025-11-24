#ifndef SHARED_H
#define SHARED_H

#include <stdbool.h>
#include <stdint.h>
typedef struct {
    float temperature;
    float humidity;
    uint16_t sensor_period_s;
    char status_msg[64];
} global_data_t;

#endif