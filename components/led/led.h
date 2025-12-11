#pragma once
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

// --- System States ---
#define LED_STATE_NORMAL 1        // Green (Idle/OK)
#define LED_STATE_ERROR 2         // Red (Fault)
#define LED_STATE_TRANSMISSION 3  // Yellow (Activity)

/**
 * @brief Initializes the LED subsystem (RMT/GPIO).
 *
 * Sets up the hardware and creates the background control task.
 *
 * @return esp_err_t ESP_OK on success.
 */
esp_err_t init_led(void);

/**
 * @brief Reports a new system state to the LED controller.
 *
 * This function is thread-safe and non-blocking. It notifies the
 * LED task to update the visual indication.
 *
 * @param[in] state One of LED_STATE_*.
 */
void led_report_state(uint32_t state);

// --- Low Level Control ---

/**
 * @brief Sets a static color instantly.
 */
void set_led_static_color(uint8_t r, uint8_t g, uint8_t b);

/**
 * @brief Sets a blinking color pattern.
 * @param period_ms Duration of one full cycle (On+Off).
 */
void set_led_blink_color(uint8_t r, uint8_t g, uint8_t b, uint16_t period_ms);

/**
 * @brief Starts the Rainbow effect (suspends main LED task).
 * Used during AP Mode or specific events.
 */
void led_rainbow_start(void);

/**
 * @brief Stops the Rainbow effect and resumes normal operation.
 */
void led_rainbow_stop(void);

#ifdef __cplusplus
}
#endif