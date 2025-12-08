#ifndef SHARED_H
#define SHARED_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    // --- MONITOR AMBIENTAL ---
    float temperature;
    float humidity;
    uint16_t sensor_period_s;
    char status_msg[64];

    // --- DADOS DO CARTÃO SD ---
    bool sd_mounted;
    float sd_free_mb;
    float sd_total_mb;
    uint32_t sd_log_entries;

    // --- DADOS DO MQTT ---
    bool mqtt_connected;
    uint32_t mqtt_sent_count;
    uint32_t mqtt_error_count;
    uint32_t mqtt_queue_depth;

    // --- DADOS DE REDE ---
    char wifi_sta_ip[16];      
    char wifi_ap_ip[16];       
    uint32_t wifi_ap_clients;  
    int8_t wifi_rssi;          
    bool wifi_is_station;
    bool wifi_is_softap;
} global_data_t;

#endif