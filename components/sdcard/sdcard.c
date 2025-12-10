#include "sdcard.h"

#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "driver/spi_common.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "led.h"
#include "sdkconfig.h"
#include "sdmmc_cmd.h"

static const char* TAG = "sdcard";
#define SD_MOUNT_POINT "/sdcard"

#define SD_PIN_MISO CONFIG_SDCARD_PIN_MISO
#define SD_PIN_MOSI CONFIG_SDCARD_PIN_MOSI
#define SD_PIN_CLK CONFIG_SDCARD_PIN_CLK
#define SD_PIN_CS CONFIG_SDCARD_PIN_CS

static sdmmc_card_t* s_card = NULL;
static bool s_mounted = false;
static spi_host_device_t s_host_slot = SPI2_HOST;

#ifdef CONFIG_SD_DEBUG_PINS
static void sdcard_log_pins(void) {
    ESP_LOGI(TAG,
             "SD SPI pins: MISO=%d, MOSI=%d, CLK=%d, CS=%d",
             SD_PIN_MISO,
             SD_PIN_MOSI,
             SD_PIN_CLK,
             SD_PIN_CS);
}
#endif

esp_err_t sdcard_init(void) {
    if (s_mounted) {
        return ESP_OK;
    }

#ifdef CONFIG_SD_DEBUG_PINS
    sdcard_log_pins();
#endif

    ESP_LOGI(TAG, "Tentando inicializar SD card (SPI mode)...");

    // 1. Configuração de Montagem
    esp_vfs_fat_sdmmc_mount_config_t mount_config = {0};
    mount_config.format_if_mount_failed = false;
    mount_config.max_files = 5;
    mount_config.allocation_unit_size = 16 * 1024;

    // 2. Configuração do Host
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    s_host_slot = host.slot;
    host.max_freq_khz = 4000;  // 4MHz para estabilidade (TFT também usa isto)

    // 3. Configuração do Bus SPI
    spi_bus_config_t bus_cfg = {0};
    bus_cfg.mosi_io_num = SD_PIN_MOSI;
    bus_cfg.miso_io_num = SD_PIN_MISO;
    bus_cfg.sclk_io_num = SD_PIN_CLK;
    bus_cfg.quadwp_io_num = -1;
    bus_cfg.quadhd_io_num = -1;
    bus_cfg.max_transfer_sz = 4000;

    // --- CORREÇÃO CRÍTICA PARA BARRAMENTO PARTILHADO ---
    // Tentamos inicializar o bus.
    esp_err_t ret =
        spi_bus_initialize(s_host_slot, &bus_cfg, SDSPI_DEFAULT_DMA);

    if (ret != ESP_OK) {
        if (ret == ESP_ERR_INVALID_STATE) {
            // ISSO É BOM! Significa que o TFT já inicializou o bus.
            // Apenas logamos como Debug e seguimos em frente.
            ESP_LOGD(TAG,
                     "SPI Bus já inicializado (partilhado com TFT). "
                     "Prosseguindo...");
        } else {
            // Erro real (ex: pinos inválidos)
            ESP_LOGE(TAG, "Falha SPI Bus Init: %s", esp_err_to_name(ret));
            led_report_state(LED_STATE_ERROR);
            return ret;
        }
    }
    // ----------------------------------------------------

    // 4. Configuração do Slot
    sdspi_device_config_t slot_config = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot_config.gpio_cs = SD_PIN_CS;
    slot_config.host_id = s_host_slot;

    // Tenta montar
    ret = esp_vfs_fat_sdspi_mount(
        SD_MOUNT_POINT, &host, &slot_config, &mount_config, &s_card);

    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Falha Mount: %s.", esp_err_to_name(ret));

        // --- CORREÇÃO: NÃO LIBERTAR BUS ---
        // Se falhar a montagem, NÃO chamamos spi_bus_free()
        // porque o TFT precisa do bus vivo.
        // spi_bus_free(s_host_slot); <--- REMOVIDO

        led_report_state(LED_STATE_ERROR);
        return ret;
    }

    s_mounted = true;

    ESP_LOGI(TAG, "SD card montado em %s", SD_MOUNT_POINT);
    return ESP_OK;
}

esp_err_t sdcard_deinit(void) {
    if (!s_mounted) {
        return ESP_OK;
    }

    ESP_LOGI(TAG, "Desmontando SD card...");

    // Tenta desmontar filesystem
    esp_err_t ret = esp_vfs_fat_sdcard_unmount(SD_MOUNT_POINT, s_card);

    // --- CORREÇÃO: NÃO LIBERTAR BUS ---
    // spi_bus_free(s_host_slot); <--- REMOVIDO
    // Mantemos o bus ativo para o TFT

    s_card = NULL;
    s_mounted = false;

    ESP_LOGI(TAG, "SD card desmontado.");
    return ret;
}

esp_err_t sdcard_format(void) {
    if (!s_mounted || s_card == NULL) return ESP_ERR_INVALID_STATE;
    return esp_vfs_fat_sdcard_format(SD_MOUNT_POINT, s_card);
}

esp_err_t sdcard_write_text(const char* path, const char* text, bool append) {
    if (!s_mounted) return ESP_ERR_INVALID_STATE;
    if (path == NULL || text == NULL) return ESP_ERR_INVALID_ARG;

    const char* mode = append ? "a" : "w";
    FILE* f = fopen(path, mode);
    if (f == NULL) {
        ESP_LOGW(TAG, "Falha fopen '%s' (errno=%d)", path, errno);
        return ESP_FAIL;
    }

    size_t len = strlen(text);
    size_t written = fwrite(text, 1, len, f);

    if (fclose(f) != 0) {
        ESP_LOGE(TAG,
                 "Falha no flush/close do arquivo '%s' (errno=%d)",
                 path,
                 errno);
        return ESP_FAIL;
    }

    if (written != len) {
        ESP_LOGW(TAG, "Short write em '%s'", path);
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t sdcard_write_line(const char* path, const char* line) {
    if (!s_mounted) return ESP_ERR_INVALID_STATE;
    if (path == NULL || line == NULL) return ESP_ERR_INVALID_ARG;

    FILE* f = fopen(path, "a");
    if (f == NULL) {
        ESP_LOGW(TAG, "Falha fopen '%s' (errno=%d)", path, errno);
        return ESP_FAIL;
    }

    int res = fprintf(f, "%s\n", line);

    if (fclose(f) != 0) {
        ESP_LOGD(TAG, "Falha ao gravar no SD (Cartão removido?)");
        return ESP_FAIL;
    }

    if (res < 0) {
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t sdcard_read_file(const char* path, char* buffer, size_t buffer_size) {
    if (!s_mounted) {
        return ESP_ERR_INVALID_STATE;
    }

    if (path == NULL || buffer == NULL || buffer_size == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    FILE* f = fopen(path, "r");
    if (f == NULL) {
        if (errno == ENOENT) {
            ESP_LOGW(TAG, "Arquivo nao encontrado: %s", path);
            return ESP_ERR_NOT_FOUND;
        }

        ESP_LOGE(TAG, "Falha fopen read '%s' (errno=%d)", path, errno);
        return ESP_FAIL;
    }

    size_t total_read = fread(buffer, 1, buffer_size - 1, f);
    fclose(f);

    buffer[total_read] = '\0';
    return ESP_OK;
}

esp_err_t sdcard_delete_file(const char* path) {
    if (!s_mounted) {
        return ESP_ERR_INVALID_STATE;
    }
    if (path == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    // unlink retorna 0 em sucesso, -1 em erro (com errno setado)
    if (unlink(path) != 0) {
        if (errno == ENOENT) {
            ESP_LOGW(TAG, "Tentativa de deletar arquivo inexistente: %s", path);
            return ESP_ERR_NOT_FOUND;
        }
        ESP_LOGE(TAG, "Falha ao deletar '%s' (errno=%d)", path, errno);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Arquivo deletado: %s", path);
    return ESP_OK;
}