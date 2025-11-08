#include "dht20.h"

/* ---- I2C configuration ---- */
#define I2C_MASTER_SCL_IO           7
#define I2C_MASTER_SDA_IO           6
#define I2C_MASTER_NUM              I2C_NUM_0
#define I2C_MASTER_FREQ_HZ          100000
#define I2C_MASTER_TX_BUF_DISABLE   0
#define I2C_MASTER_RX_BUF_DISABLE   0
#define I2C_MASTER_TIMEOUT_MS       1000    

static const char *TAG = "DHT20";
#define DHT20_MEASURE_CMD_0 0xAC
#define DHT20_MEASURE_CMD_1 0x33
#define DHT20_MEASURE_CMD_2 0x00
#define DHT20_MEASURE_DELAY_MS 80
#define DHT20_READ_LEN 7
#define I2C_TIMEOUT_TICKS (I2C_MASTER_TIMEOUT_MS / portTICK_PERIOD_MS)

static uint8_t dht20_crc8(const uint8_t *data, size_t len)
{
    uint8_t crc = 0xFF; // inicialização comum; se tiveres problemas tenta 0x00
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++) {
            if (crc & 0x80) crc = (crc << 1) ^ 0x31;
            else crc <<= 1;
        }
    }
    return crc;
}

/* Envia comando de trigger (0xAC 0x33 0x00) */
static esp_err_t dht20_send_measure_command(i2c_master_dev_handle_t dev_handle,
                                    const uint8_t *cmd, size_t len)
{
    return i2c_master_transmit(dev_handle, cmd, len,
                               I2C_MASTER_TIMEOUT_MS / portTICK_PERIOD_MS);
}

/* Lê 7 bytes do sensor (status + 5 dados + checksum) */
static esp_err_t dht20_read_raw(i2c_master_dev_handle_t dev_handle, uint8_t *buf, size_t buf_len)
{
    if (buf_len < DHT20_READ_LEN) return ESP_ERR_INVALID_ARG;
    return i2c_master_receive(dev_handle, buf, DHT20_READ_LEN, I2C_TIMEOUT_TICKS);
}   

/* API pública: lê temperatura e humidade */
esp_err_t dht20_read(i2c_master_dev_handle_t dev_handle, float *temperature_c, float *humidity_percent)
{
    esp_err_t err;
    uint8_t raw[DHT20_READ_LEN];

    // 1) Pedir medição
    err = dht20_send_measure_command(dev_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao enviar comando de medição: 0x%x", err);
        return err;
    }

    // 2) Esperar o tempo de medição (datasheet ~80 ms)
    vTaskDelay(pdMS_TO_TICKS(DHT20_MEASURE_DELAY_MS));

    // 3) Ler os 7 bytes
    err = dht20_read_raw(dev_handle, raw, sizeof(raw));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao ler dados do sensor: 0x%x", err);
        return err;
    }

    // 4) Opcional: verificar se todos bytes são zero (sinal de erro de leitura)
    bool all_zero = true;
    for (int i = 0; i < DHT20_READ_LEN; ++i) {
        if (raw[i] != 0x00) { all_zero = false; break; }
    }
    if (all_zero) {
        ESP_LOGW(TAG, "Dados lidos todos a zero — possivel erro de ligação");
        return ESP_ERR_INVALID_RESPONSE;
    }

    // 5) Verificar checksum/CRC (recomenda-se)
    uint8_t computed_crc = dht20_crc8(&raw[0], DHT20_READ_LEN - 1); // calcula CRC sobre os primeiros 6 bytes
    uint8_t sensor_crc = raw[DHT20_READ_LEN - 1];
    if (computed_crc != sensor_crc) {
        ESP_LOGW(TAG, "Checksum CRC inválido (calc=0x%02X read=0x%02X). Dados: %02X %02X %02X %02X %02X %02X %02X",
                 computed_crc, sensor_crc,
                 raw[0], raw[1], raw[2], raw[3], raw[4], raw[5], raw[6]);
        // Se preferires, podes devolver erro aqui:
        return ESP_ERR_INVALID_CRC;
    }

    // 6) Extrair raw humidity (20 bits) e raw temperature (20 bits)
    // raw[0] = status
    uint32_t hum_raw = ((uint32_t)raw[1] << 12) | ((uint32_t)raw[2] << 4) | ((uint32_t)raw[3] >> 4);
    uint32_t temp_raw = (((uint32_t)raw[3] & 0x0F) << 16) | ((uint32_t)raw[4] << 8) | (uint32_t)raw[5];

    // 7) Converter para valores reais
    float humidity = (float)hum_raw * 100.0f / 1048576.0f; // 2^20 = 1048576
    float temperature = (float)temp_raw * 200.0f / 1048576.0f - 50.0f;

    // 8) Guardar nos ponteiros de saída (se fornecidos)
    if (humidity_percent) *humidity_percent = humidity;
    if (temperature_c) *temperature_c = temperature;

    ESP_LOGI(TAG, "DHT20: hum_raw=%u hum=%.2f%% temp_raw=%u temp=%.2f°C",
             hum_raw, humidity, temp_raw, temperature);

    return ESP_OK;
}

/* ---- I2C bus/device initialization ---- */
esp_err_t dht20_init(i2c_master_bus_handle_t *bus_handle, i2c_master_dev_handle_t *dev_handle)
{
    i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_MASTER_NUM,
        .sda_io_num = I2C_MASTER_SDA_IO,
        .scl_io_num = I2C_MASTER_SCL_IO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, bus_handle));

    i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = DHT20_ADDR,
        .scl_speed_hz = I2C_MASTER_FREQ_HZ,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(*bus_handle, &dev_config, dev_handle));

    ESP_LOGI(TAG, "I2C initialized successfully");

    vTaskDelay(pdMS_TO_TICKS(100)); // tempo de arranque do DHT20

    uint8_t cmd = 0x71;
    uint8_t status;
    ESP_ERROR_CHECK(i2c_master_transmit_receive(*dev_handle, &cmd, 1, &status, 1, pdMS_TO_TICKS(100)));

    ESP_LOGI(TAG, "DHT20 status: 0x%02X", status);

    if (status & 0x18) { // bits de busy/erro
        ESP_LOGW(TAG, "DHT20 ainda a iniciar, a aguardar...");
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
