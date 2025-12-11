#include "dht20.h"

#include "driver/i2c_master.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led.h"
#include "logger.h"
#include "sdkconfig.h"
#include "shared.h"

#define DHT20_ADDR 0x38
#define TAG "dht20"
#define DHT20_MEASURE_CMD_0 0xAC
#define DHT20_MEASURE_CMD_1 0x33
#define DHT20_MEASURE_CMD_2 0x00
#define DHT20_MEASURE_DELAY_MS 80
#define DHT20_READ_LEN 7
#define I2C_TIMEOUT_TICKS (1000 / portTICK_PERIOD_MS)

#define I2C_MASTER_SCL_IO CONFIG_DHT20_I2C_SCL_GPIO
#define I2C_MASTER_SDA_IO CONFIG_DHT20_I2C_SDA_GPIO
#define I2C_MASTER_NUM CONFIG_DHT20_I2C_PORT
#define I2C_MASTER_FREQ_HZ CONFIG_DHT20_I2C_FREQ_HZ

static i2c_master_bus_handle_t bus_handle;
static i2c_master_dev_handle_t dev_handle;

extern volatile global_data_t global_data;

/*
 * Main Sensor Task.
 * Coordinates reading, state update, and notifying the Logger.
 */
static void sensor_task(void* pvParameters) {
    (void)pvParameters;
    float temperature = 0.0f;
    float humidity = 0.0f;

    while (1) {
        // 1. Perform Hardware Read
        esp_err_t err = dht20_read(&temperature, &humidity);

        if (err == ESP_OK) {
            // 2. Update Global State (Shared Memory)
            global_data.temperature = temperature;
            global_data.humidity = humidity;
            ESP_LOGI(TAG,
                     "%.1f C, %.1f %% (Period: %d sec)",
                     temperature,
                     humidity,
                     global_data.sensor_period_s);
        } else {
            // 3. Handle Errors
            ESP_LOGE(TAG, "Read Failed (err=%d)", err);
            snprintf((char*)global_data.status_msg,
                     sizeof(global_data.status_msg),
                     "Sensor Error");
            led_report_state(LED_STATE_ERROR);
        }

        // 4. Trigger Data Logging (SD Card & MQTT)
        sensor_logger_notify_event();

        // 5. Sleep for configured period
        vTaskDelay(pdMS_TO_TICKS(global_data.sensor_period_s * 1000));
    }
}

/*
 * Helper: Calculates CRC8 for DHT20 data validation.
 * Polynomial: x^8 + x^5 + x^4 + 1 (0x31)
 */
static uint8_t dht20_crc8(const uint8_t* data, size_t len) {
    uint8_t crc = 0xFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++) {
            crc = (crc & 0x80) ? (crc << 1) ^ 0x31 : (crc << 1);
        }
    }
    return crc;
}

static esp_err_t dht20_send_measure_command(void) {
    uint8_t cmd[3] = {
        DHT20_MEASURE_CMD_0, DHT20_MEASURE_CMD_1, DHT20_MEASURE_CMD_2};
    return i2c_master_transmit(dev_handle, cmd, 3, I2C_TIMEOUT_TICKS);
}

static esp_err_t dht20_read_raw(uint8_t* buf) {
    return i2c_master_receive(
        dev_handle, buf, DHT20_READ_LEN, I2C_TIMEOUT_TICKS);
}

esp_err_t dht20_init(void) {
    // 1. Initialize I2C Master Bus
    i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_MASTER_NUM,
        .sda_io_num = I2C_MASTER_SDA_IO,
        .scl_io_num = I2C_MASTER_SCL_IO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus_handle));

    // 2. Add DHT20 Device to Bus
    i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = DHT20_ADDR,
        .scl_speed_hz = I2C_MASTER_FREQ_HZ,
    };
    ESP_ERROR_CHECK(
        i2c_master_bus_add_device(bus_handle, &dev_config, &dev_handle));

    // 3. Stabilization Delay & Task Creation
    vTaskDelay(pdMS_TO_TICKS(100));
    xTaskCreate(sensor_task, "sensor_task", 4096, NULL, 5, NULL);

    return ESP_OK;
}

esp_err_t dht20_read(float* temperature_c, float* humidity_percent) {
    uint8_t raw[DHT20_READ_LEN];

    // 1. Trigger Measurement
    ESP_RETURN_ON_ERROR(
        dht20_send_measure_command(), TAG, "Failed to send measure command");

    // 2. Wait for conversion (80ms per datasheet)
    vTaskDelay(pdMS_TO_TICKS(DHT20_MEASURE_DELAY_MS));

    // 3. Read Result
    ESP_RETURN_ON_ERROR(dht20_read_raw(raw), TAG, "Failed to read sensor data");

    // 4. Verify Integrity
    uint8_t crc = dht20_crc8(raw, DHT20_READ_LEN - 1);
    if (crc != raw[DHT20_READ_LEN - 1]) {
        ESP_LOGW(TAG, "CRC Mismatch");
        return ESP_ERR_INVALID_CRC;
    }

    // 5. Convert Raw Bytes to Floats
    uint32_t hum_raw = ((uint32_t)raw[1] << 12) | ((uint32_t)raw[2] << 4) |
                       ((uint32_t)raw[3] >> 4);
    uint32_t temp_raw = (((uint32_t)raw[3] & 0x0F) << 16) |
                        ((uint32_t)raw[4] << 8) | (uint32_t)raw[5];

    if (humidity_percent)
        *humidity_percent = (float)hum_raw * 100.0f / 1048576.0f;
    if (temperature_c)
        *temperature_c = (float)temp_raw * 200.0f / 1048576.0f - 50.0f;

    return ESP_OK;
}