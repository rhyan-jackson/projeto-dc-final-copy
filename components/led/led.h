/**
 * @file led.h
 * @brief API for initializing and controlling the status LED (GPIO or Addressable).
 *
 * This module provides functions to initialize the LED peripheral and control its
 * color and blinking behavior, suitable for microcontrollers like the ESP32.
 */

#pragma once
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

// -----------------------------------------------------------------------------
// Definições de Estados do Sistema (Conforme Requisitos)
// -----------------------------------------------------------------------------
// Usados para comunicar com a tarefa via led_report_state()
#define LED_STATE_NORMAL       1   // Estado Normal (Verde)
#define LED_STATE_ERROR        2   // Estado de Erro (Vermelho)
#define LED_STATE_TRANSMISSION 3   // Estado de Transmissão (Amarelo)

/**
 * @brief Initializes the LED (GPIO or Addressable LED) peripheral.
 *
 * Configures the necessary hardware peripheral (e.g., RMT for Addressable LEDs or GPIO)
 * and ensures the LED is turned off upon startup.
 * Creates the internal FreeRTOS task responsible for listening to notifications.
 *
 * @return esp_err_t ESP_OK if the initialization is successful, an error code otherwise.
 */
esp_err_t init_led(void);

/**
 * @brief Envia uma notificação para a tarefa de controlo do LED.
 * * Esta função é thread-safe e deve ser usada pelas outras tarefas (Main, Sensor, WiFi)
 * para reportar o estado do sistema sem precisarem de saber manipular TaskHandles.
 * * @param state Um dos defines: LED_STATE_NORMAL, LED_STATE_ERROR ou LED_STATE_TRANSMISSION
 */
void led_report_state(uint32_t state);

// -----------------------------------------------------------------------------
// Low Level LED Control Functions (Usadas internamente ou para debug)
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

/**
 * @brief Inicia o efeito arco-íris (Rainbow Mode).
 * * Esta função suspende a tarefa principal do LED e cria uma tarefa temporária
 * para gerar o efeito visual.
 */
void led_rainbow_start(void);

/**
 * @brief Para o efeito arco-íris.
 * * Remove a tarefa do arco-íris, retoma a tarefa principal e restaura
 * o estado anterior do LED.
 */
void led_rainbow_stop(void);

#ifdef __cplusplus
}
#endif