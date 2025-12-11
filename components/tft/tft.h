#pragma once
#include <stdint.h>

#include "esp_err.h"
#include "st7735.h"

/**
 * @name Color Definitions
 * @brief Wrapper definitions for standard ST7735 colors to abstract the driver.
 * @{
 */
#define TFT_BLACK ST7735_BLACK
#define TFT_WHITE ST7735_WHITE
#define TFT_RED ST7735_RED
#define TFT_GREEN ST7735_GREEN
#define TFT_BLUE ST7735_BLUE
#define TFT_YELLOW ST7735_YELLOW
/** @} */

/**
 * @brief Initialize the Display Subsystem.
 *
 * Configures the SPI bus, initializes the ST7735 driver, sets up
 * the backlight PWM, and creates Power Management locks to prevent
 * visual glitches during deep sleep transitions.
 *
 * @return esp_err_t ESP_OK on success, or specific driver error code.
 */
esp_err_t tft_init(void);

/**
 * @brief Fills the entire screen with a solid color.
 * @param[in] color The 16-bit RGB565 color to fill.
 */
void tft_fill_screen(uint16_t color);

/**
 * @brief Draws a filled rectangle.
 *
 * Essential for clearing specific graph areas or drawing UI bars.
 *
 * @param[in] x     Top-left X coordinate.
 * @param[in] y     Top-left Y coordinate.
 * @param[in] w     Width of the rectangle.
 * @param[in] h     Height of the rectangle.
 * @param[in] color Fill color (RGB565).
 */
void tft_fill_rect(
    uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);

/**
 * @brief Writes a text string to the display.
 *
 * @param[in] x     X coordinate.
 * @param[in] y     Y coordinate.
 * @param[in] text  Pointer to the null-terminated string.
 * @param[in] color Font color.
 * @param[in] bg    Background color (useful for overwriting old text).
 * @param[in] size  Font scaling factor (1 = default 5x7).
 */
void tft_write(uint16_t x,
               uint16_t y,
               const char* text,
               uint16_t color,
               uint16_t bg,
               uint8_t size);

/**
 * @brief Draws a single pixel.
 * @param[in] x     X coordinate.
 * @param[in] y     Y coordinate.
 * @param[in] color Pixel color.
 */
void tft_pixel(uint16_t x, uint16_t y, uint16_t color);

/**
 * @brief Initializes the Backlight PWM and Auto-Brightness.
 *
 * Sets up the LEDC timer and the ADC channel for the photoresistor.
 * This is called internally by tft_init().
 *
 * @return esp_err_t ESP_OK on success.
 */
esp_err_t tft_backlight_init(void);

/**
 * @brief FreeRTOS task for automatic brightness adjustment.
 *
 * Periodically reads the ADC and adjusts PWM duty cycle based on ambient light.
 *
 * @param[in] pvParameters Unused.
 */
void tft_backlight_task(void* pvParameters);