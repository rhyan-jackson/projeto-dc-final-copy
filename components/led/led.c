#include "led.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led_strip.h"

static const char* TAG = "LED";

#define LED_GPIO CONFIG_BLINK_GPIO

// Task Handles
static TaskHandle_t xLedNotifyTaskHandle = NULL;  // Listens for system states
static TaskHandle_t xMainLedTaskHandle = NULL;    // Executes blinking/static
static TaskHandle_t xRainbowTaskHandle = NULL;    // Executes rainbow effect

static led_strip_handle_t led_strip;

typedef struct {
    uint8_t red;
    uint8_t green;
    uint8_t blue;
} rgb;

// Shared State
static volatile rgb current_color = {0, 0, 0};
static volatile bool blink_activate = 0;
static volatile bool blink_alternate = 1;
static volatile uint16_t period = 1000;

/*
 * Task: Listener
 * Waits for notifications from other parts of the system and updates color
 * config.
 */
static void vTaskLedControl(void* pvParameters) {
    uint32_t command = 0;
    for (;;) {
        xTaskNotifyWait(0, 0, &command, portMAX_DELAY);

        if (command == LED_STATE_ERROR) {
            set_led_static_color(16, 0, 0);  // Red
        } else if (command == LED_STATE_NORMAL) {
            set_led_static_color(0, 16, 0);  // Green
        } else if (command == LED_STATE_TRANSMISSION) {
            set_led_blink_color(16, 16, 0, 500);  // Yellow Blink
        }
    }
}

/*
 * Task: Actuator
 * Applies the current color config to the hardware loop.
 */
void led_task(void* arg) {
    while (1) {
        if (blink_activate) {
            if (blink_alternate) {
                led_strip_set_pixel(led_strip,
                                    0,
                                    current_color.red,
                                    current_color.green,
                                    current_color.blue);
            } else {
                led_strip_set_pixel(led_strip, 0, 0, 0, 0);
            }
            blink_alternate ^= 1;
        } else {
            led_strip_set_pixel(led_strip,
                                0,
                                current_color.red,
                                current_color.green,
                                current_color.blue);
        }
        led_strip_refresh(led_strip);
        vTaskDelay(pdMS_TO_TICKS(period));
    }
}

/*
 * Task: Rainbow Effect
 * Overrides normal operation with a color cycle.
 */
void led_rainbow(void* arg) {
    const int VELOCITY_MS = 50;
    const int BRIGHTNESS = 16;

    int r = BRIGHTNESS, g = 0, b = 0;

    while (1) {
        // Red -> Yellow
        for (int i = 0; i < BRIGHTNESS; i++) {
            g++;
            led_strip_set_pixel(led_strip, 0, r, g, b);
            led_strip_refresh(led_strip);
            vTaskDelay(pdMS_TO_TICKS(VELOCITY_MS));
        }
        // Yellow -> Green
        for (int i = 0; i < BRIGHTNESS; i++) {
            r--;
            led_strip_set_pixel(led_strip, 0, r, g, b);
            led_strip_refresh(led_strip);
            vTaskDelay(pdMS_TO_TICKS(VELOCITY_MS));
        }
        // Green -> Cyan
        for (int i = 0; i < BRIGHTNESS; i++) {
            b++;
            led_strip_set_pixel(led_strip, 0, r, g, b);
            led_strip_refresh(led_strip);
            vTaskDelay(pdMS_TO_TICKS(VELOCITY_MS));
        }
        // Cyan -> Blue
        for (int i = 0; i < BRIGHTNESS; i++) {
            g--;
            led_strip_set_pixel(led_strip, 0, r, g, b);
            led_strip_refresh(led_strip);
            vTaskDelay(pdMS_TO_TICKS(VELOCITY_MS));
        }
        // Blue -> Magenta
        for (int i = 0; i < BRIGHTNESS; i++) {
            r++;
            led_strip_set_pixel(led_strip, 0, r, g, b);
            led_strip_refresh(led_strip);
            vTaskDelay(pdMS_TO_TICKS(VELOCITY_MS));
        }
        // Magenta -> Red
        for (int i = 0; i < BRIGHTNESS; i++) {
            b--;
            led_strip_set_pixel(led_strip, 0, r, g, b);
            led_strip_refresh(led_strip);
            vTaskDelay(pdMS_TO_TICKS(VELOCITY_MS));
        }
    }
}

// --- Public API ---

void led_report_state(uint32_t state) {
    if (xLedNotifyTaskHandle != NULL) {
        xTaskNotify(xLedNotifyTaskHandle, state, eSetValueWithOverwrite);
    }
}

esp_err_t init_led(void) {
    ESP_LOGI(TAG, "Initializing Addressable LED...");

    led_strip_config_t strip_config = {
        .strip_gpio_num = LED_GPIO,
        .max_leds = 1,
    };

    led_strip_rmt_config_t rmt_config = {
        .resolution_hz = 10 * 1000 * 1000,
        .flags.with_dma = false,
    };

    esp_err_t ret =
        led_strip_new_rmt_device(&strip_config, &rmt_config, &led_strip);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "LED Strip Init Failed: %s", esp_err_to_name(ret));
        return ret;
    }

    led_strip_clear(led_strip);

    // Save task handle to allow suspension later
    xTaskCreate(led_task, "led_task", 2048, NULL, 5, &xMainLedTaskHandle);
    xTaskCreate(
        vTaskLedControl, "led_ctrl", 2048, NULL, 5, &xLedNotifyTaskHandle);

    ESP_LOGI(TAG, "LED Initialized.");
    return ESP_OK;
}

void set_led_static_color(uint8_t r, uint8_t g, uint8_t b) {
    current_color = (rgb){r, g, b};
    blink_activate = 0;
}

void set_led_blink_color(uint8_t r, uint8_t g, uint8_t b, uint16_t period_ms) {
    current_color = (rgb){r, g, b};
    blink_activate = 1;
    period = period_ms;
}

void led_rainbow_start() {
    if (xRainbowTaskHandle != NULL) return;

    ESP_LOGI(TAG, "Starting Rainbow Mode");

    // Suspend normal blinking to avoid conflict
    if (xMainLedTaskHandle != NULL) {
        vTaskSuspend(xMainLedTaskHandle);
    }

    xTaskCreate(led_rainbow, "led_rainbow", 2048, NULL, 5, &xRainbowTaskHandle);
}

void led_rainbow_stop() {
    if (xRainbowTaskHandle != NULL) {
        ESP_LOGI(TAG, "Stopping Rainbow Mode");

        vTaskDelete(xRainbowTaskHandle);
        xRainbowTaskHandle = NULL;

        // Restore state
        led_strip_set_pixel(led_strip,
                            0,
                            current_color.red,
                            current_color.green,
                            current_color.blue);
        led_strip_refresh(led_strip);

        if (xMainLedTaskHandle != NULL) {
            vTaskResume(xMainLedTaskHandle);
        }
    }
}