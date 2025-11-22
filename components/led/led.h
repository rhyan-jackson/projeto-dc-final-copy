/**
 * @file led.h
 * @brief API for initializing and controlling the status LED (GPIO or Addressable).
 *
 * This module provides functions to initialize the LED peripheral and control its
 * color and blinking behavior, suitable for microcontrollers like the ESP32.
 */

#pragma once
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initializes the LED (GPIO or Addressable LED) peripheral.
 *
 * Configures the necessary hardware peripheral (e.g., RMT for Addressable LEDs or GPIO)
 * and ensures the LED is turned off upon startup.
 *
 * @return esp_err_t ESP_OK if the initialization is successful, an error code otherwise.
 */
esp_err_t init_led(void);

// -----------------------------------------------------------------------------
// LED Color Control Functions
// -----------------------------------------------------------------------------

/**
 * @brief Sets a static, non-blinking color for the LED.
 *
 * The LED will maintain this color until another control function is called.
 * For Addressable LEDs, this color will be applied to all segments.
 *
 * @param r The Red component value (0-255).
 * @param g The Green component value (0-255).
 * @param b The Blue component value (0-255).
 */
void set_led_static_color(uint8_t r, uint8_t g, uint8_t b);


/**
 * @brief Sets the LED color and starts a blinking sequence.
 *
 * The LED will cycle between the specified color (r, g, b) and off,
 * with the period defined by `period_ms`.
 *
 * @param r The Red component value (0-255).
 * @param g The Green component value (0-255).
 * @param b The Blue component value (0-255).
 * @param period_ms The total duration (in milliseconds) of one blink cycle (ON + OFF time).
 */
void set_led_blink_color(uint8_t r, uint8_t g, uint8_t b, uint16_t period_ms);

#ifdef __cplusplus
}
#endif