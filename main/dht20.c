#include "dht20.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2c_master.h"

#define DHT20_ADDR 0x38
#define TAG "DHT20"
#define I2C_MASTER_SCL_IO 7
#define I2C_MASTER_SDA_IO 6
#define I2C_MASTER_NUM I2C_NUM_0
#define I2C_MASTER_FREQ_HZ 100000
#define DHT20_MEASURE_CMD_0 0xAC
#define DHT20_MEASURE_CMD_1 0x33
#define DHT20_MEASURE_CMD_2 0x00
#define DHT20_MEASURE_DELAY_MS 80
#define DHT20_READ_LEN 7
#define I2C_TIMEOUT_TICKS (1000 / portTICK_PERIOD_MS)

static i2c_master_bus_handle_t bus_handle;
static i2c_master_dev_handle_t dev_handle;

static uint8_t dht20_crc8(const uint8_t *data, size_t len) // TODO: Estudar como funciona o crc8 a partir do manual (documentar)
{
    uint8_t crc = 0xFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++) {
            crc = (crc & 0x80) ? (crc << 1) ^ 0x31 : (crc << 1);
        }
    }
    return crc;
}

static esp_err_t dht20_send_measure_command(void)
{
    uint8_t cmd[3] = {DHT20_MEASURE_CMD_0, DHT20_MEASURE_CMD_1, DHT20_MEASURE_CMD_2}; // TODO: Verificar estrutura do cmd (documentar)
    return i2c_master_transmit(dev_handle, cmd, 3, I2C_TIMEOUT_TICKS);
}

static esp_err_t dht20_read_raw(uint8_t *buf)
{
    return i2c_master_receive(dev_handle, buf, DHT20_READ_LEN, I2C_TIMEOUT_TICKS);
}

esp_err_t dht20_init_auto(void)
{
    i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_MASTER_NUM,
        .sda_io_num = I2C_MASTER_SDA_IO,
        .scl_io_num = I2C_MASTER_SCL_IO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus_handle));

    i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = DHT20_ADDR,
        .scl_speed_hz = I2C_MASTER_FREQ_HZ,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus_handle, &dev_config, &dev_handle));

    vTaskDelay(pdMS_TO_TICKS(100)); // espera sensor iniciar
    return ESP_OK;
}

esp_err_t dht20_read_auto(float *temperature_c, float *humidity_percent)
{
    uint8_t raw[DHT20_READ_LEN];
    ESP_RETURN_ON_ERROR(dht20_send_measure_command(), TAG, "Falha ao enviar comando");
    vTaskDelay(pdMS_TO_TICKS(DHT20_MEASURE_DELAY_MS));
    ESP_RETURN_ON_ERROR(dht20_read_raw(raw), TAG, "Falha ao ler sensor");

    uint8_t crc = dht20_crc8(raw, DHT20_READ_LEN - 1); // TODO: Verificar por que é -1 (documentar)
    if (crc != raw[DHT20_READ_LEN - 1]) {
        ESP_LOGW(TAG, "CRC inválido");
        return ESP_ERR_INVALID_CRC;
    }

    uint32_t hum_raw = ((uint32_t)raw[1] << 12) | ((uint32_t)raw[2] << 4) | ((uint32_t)raw[3] >> 4);
    uint32_t temp_raw = (((uint32_t)raw[3] & 0x0F) << 16) | ((uint32_t)raw[4] << 8) | (uint32_t)raw[5];

    if (humidity_percent) *humidity_percent = (float)hum_raw * 100.0f / 1048576.0f;
    if (temperature_c) *temperature_c = (float)temp_raw * 200.0f / 1048576.0f - 50.0f;

    return ESP_OK;
}