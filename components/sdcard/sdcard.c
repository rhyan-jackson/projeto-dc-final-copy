#include "sdkconfig.h"
#include "sdcard.h"
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <errno.h>
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "driver/spi_common.h"

static const char *TAG = "sdcard";
#define SD_MOUNT_POINT "/sdcard"

#define SD_PIN_MISO  CONFIG_SDCARD_PIN_MISO
#define SD_PIN_MOSI  CONFIG_SDCARD_PIN_MOSI
#define SD_PIN_CLK   CONFIG_SDCARD_PIN_CLK
#define SD_PIN_CS    CONFIG_SDCARD_PIN_CS


static sdmmc_card_t *s_card = NULL;
static bool s_mounted = false;
static spi_host_device_t s_host_slot;

// Optional: log SPI pins used (enable in menuconfig: CONFIG_SD_DEBUG_PINS)
#ifdef CONFIG_SD_DEBUG_PINS
static void sdcard_log_pins(void)
{
    ESP_LOGI(TAG, "SD SPI pins: MISO=%d, MOSI=%d, CLK=%d, CS=%d",
             SD_PIN_MISO, SD_PIN_MOSI, SD_PIN_CLK, SD_PIN_CS);
}
#endif

esp_err_t sdcard_init(void)
{
    if (s_mounted) {
        return ESP_OK;
    }

#ifdef CONFIG_SD_DEBUG_PINS
    sdcard_log_pins();
#endif

    ESP_LOGI(TAG, "Initializing SD card (SPI mode)");

    // Mount configuration: no auto-format on failure, allow multiple open files
    esp_vfs_fat_sdmmc_mount_config_t mount_config = {0};
    mount_config.format_if_mount_failed = false;  // NEVER auto-format in init
    mount_config.max_files = 10;
    mount_config.allocation_unit_size = 16 * 1024;

    // SDSPI host configuration
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    s_host_slot = host.slot;

    // SPI bus configuration
    spi_bus_config_t bus_cfg = {0};
    bus_cfg.mosi_io_num = SD_PIN_MOSI;
    bus_cfg.miso_io_num = SD_PIN_MISO;
    bus_cfg.sclk_io_num = SD_PIN_CLK;
    bus_cfg.quadwp_io_num = -1;
    bus_cfg.quadhd_io_num = -1;
    bus_cfg.max_transfer_sz = 4000;

    esp_err_t ret = spi_bus_initialize(s_host_slot, &bus_cfg, SDSPI_DEFAULT_DMA);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize SPI bus: %s (errno=%d)", esp_err_to_name(ret), errno);
        return ret;
    }

    // SD-over-SPI device configuration (CS pin + host ID)
    sdspi_device_config_t slot_config = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot_config.gpio_cs = SD_PIN_CS;
    slot_config.host_id = s_host_slot;

    // Mount FAT filesystem at /sdcard
    ret = esp_vfs_fat_sdspi_mount(SD_MOUNT_POINT, &host, &slot_config,
                                  &mount_config, &s_card);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to mount filesystem: %s (errno=%d)", esp_err_to_name(ret), errno);
        spi_bus_free(s_host_slot);
        return ret;
    }

    s_mounted = true;

    ESP_LOGI(TAG, "SD card mounted at %s", SD_MOUNT_POINT);
    sdmmc_card_print_info(stdout, s_card);

    return ESP_OK;
}

esp_err_t sdcard_deinit(void)
{
    if (!s_mounted) {
        return ESP_OK;
    }

    ESP_LOGI(TAG, "Unmounting SD card");

    esp_err_t ret = esp_vfs_fat_sdcard_unmount(SD_MOUNT_POINT, s_card);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to unmount filesystem: %s (errno=%d)", esp_err_to_name(ret), errno);
        // Even if unmount fails, still try to free the SPI bus
    }

    spi_bus_free(s_host_slot);

    s_card = NULL;
    s_mounted = false;

    ESP_LOGI(TAG, "SD card unmounted and SPI bus freed");
    return ret;
}

esp_err_t sdcard_format(void)
{
    if (!s_mounted || s_card == NULL) {
        ESP_LOGE(TAG, "Cannot format: SD card not mounted (errno=%d)", errno);
        return ESP_ERR_INVALID_STATE;
    }

    ESP_LOGW(TAG, "Formatting SD card at %s (ALL DATA WILL BE LOST)", SD_MOUNT_POINT);

    esp_err_t ret = esp_vfs_fat_sdcard_format(SD_MOUNT_POINT, s_card);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to format SD card: %s (errno=%d)", esp_err_to_name(ret), errno);
        return ret;
    }

    ESP_LOGI(TAG, "SD card formatted successfully");
    return ESP_OK;
}

esp_err_t sdcard_write_text(const char *path, const char *text, bool append)
{
    if (!s_mounted) {
        ESP_LOGE(TAG, "SD not mounted");
        return ESP_ERR_INVALID_STATE;
    }

    if (path == NULL || text == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    const char *mode = append ? "a" : "w";

    ESP_LOGI(TAG, "Writing to file: %s (mode=%s)", path, mode);
    FILE *f = fopen(path, mode);
    if (f == NULL) {
        ESP_LOGE(TAG, "Failed to open file for writing");
        return ESP_FAIL;
    }

    size_t len = strlen(text);
    size_t written = fwrite(text, 1, len, f);
    fclose(f);

    if (written != len) {
        ESP_LOGE(TAG, "Short write: expected %d bytes, wrote %d",
                 (int)len, (int)written);
        return ESP_FAIL;
    }

    return ESP_OK;
}

esp_err_t sdcard_write_line(const char *path, const char *line)
{
    if (!s_mounted) {
        ESP_LOGE(TAG, "SD not mounted");
        return ESP_ERR_INVALID_STATE;
    }

    if (path == NULL || line == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    FILE *f = fopen(path, "a");
    if (f == NULL) {
        ESP_LOGE(TAG, "Failed to open file for appending");
        return ESP_FAIL;
    }

    int res = fprintf(f, "%s\n", line);
    fclose(f);

    if (res < 0) {
        ESP_LOGE(TAG, "fprintf failed");
        return ESP_FAIL;
    }

    return ESP_OK;
}

esp_err_t sdcard_read_file(const char *path, char *buffer, size_t buffer_size)
{
    if (!s_mounted) {
        ESP_LOGE(TAG, "SD not mounted");
        return ESP_ERR_INVALID_STATE;
    }

    if (path == NULL || buffer == NULL || buffer_size == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    ESP_LOGI(TAG, "Reading file: %s", path);

    FILE *f = fopen(path, "r");
    if (f == NULL) {
        ESP_LOGE(TAG, "Failed to open file for reading: %s (errno=%d)",
                strerror(errno), errno);
        return ESP_FAIL;
    }

    // Read up to buffer_size - 1 bytes so we can null-terminate
    size_t total_read = fread(buffer, 1, buffer_size - 1, f);
    fclose(f);

    // Ensure null-terminated string
    buffer[total_read] = '\0';

    ESP_LOGI(TAG, "Read %d bytes from file", (int)total_read);
    return ESP_OK;
}
