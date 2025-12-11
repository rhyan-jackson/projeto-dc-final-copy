#include "graph.h"

#include <math.h>
#include <stdio.h>

// Global cursor position (X-axis pixel offset)
static uint16_t cursor_x = 0;

/*
 * Helper: Maps a float value (0-100) to a vertical pixel coordinate.
 * Inverts the Y-axis so that higher values draw 'higher' on screen.
 */
static uint16_t map_val_to_y(float val) {
    if (val > VAL_MAX) val = VAL_MAX;
    if (val < VAL_MIN) val = VAL_MIN;

    float ratio = (val - VAL_MIN) / (VAL_MAX - VAL_MIN);
    uint16_t pixel_h = (uint16_t)(ratio * GRAPH_H);
    uint16_t y_base = 80 - GRAPH_MARGIN_BOTTOM;

    return y_base - pixel_h;
}

// --- Public Functions ---

void graph_draw_axes(void) {
    tft_fill_screen(TFT_BLACK);

    // 1. Draw Axes Lines
    tft_fill_rect(GRAPH_MARGIN_LEFT, 5, 1, 80 - GRAPH_MARGIN_BOTTOM, COL_AXIS);
    tft_fill_rect(
        GRAPH_MARGIN_LEFT, 80 - GRAPH_MARGIN_BOTTOM, GRAPH_W, 1, COL_AXIS);

    // 2. Draw Numeric Labels
    tft_write(0, 5, "100", TFT_YELLOW, TFT_BLACK, 1);
    tft_write(5, 80 - 15, "0", TFT_YELLOW, TFT_BLACK, 1);

    // 3. Draw Legend (T=Red, H=Blue)
    tft_write(30, 2, "T:", COL_TEMP, TFT_BLACK, 1);
    tft_write(95, 2, "H:", COL_HUM, TFT_BLACK, 1);

    cursor_x = 0;
}

void graph_plot_point(float temp, float hum) {
    // 1. Wrap-Around Logic
    // If the cursor exceeds the width, reset to 0 and clear the old data area.
    if (cursor_x >= GRAPH_W) {
        // Adjust Y to 6 (just below top text) to avoid erasing the header
        tft_fill_rect(GRAPH_MARGIN_LEFT + 1,
                      6,
                      GRAPH_W,
                      80 - GRAPH_MARGIN_BOTTOM - 6,
                      TFT_BLACK);
        cursor_x = 0;
    }

    // 2. Calculate coordinates
    uint16_t px = GRAPH_MARGIN_LEFT + 1 + cursor_x;
    uint16_t py_temp = map_val_to_y(temp);
    uint16_t py_hum = map_val_to_y(hum);

    // 3. Erase current column
    // This removes any old pixels at this X position before drawing new ones.
    tft_fill_rect(px, 6, 1, 80 - GRAPH_MARGIN_BOTTOM - 6, TFT_BLACK);

    // 4. Draw Data Points
    tft_pixel(px, py_temp, COL_TEMP);
    tft_pixel(px, py_hum, COL_HUM);

    // 5. Update Numeric Header Values
    char buf[16];

    // Update Temperature Text
    snprintf(buf, sizeof(buf), "%.1f C ", temp);
    tft_write(45, 2, buf, COL_TEMP, TFT_BLACK, 1);

    // Update Humidity Text
    snprintf(buf, sizeof(buf), "%.1f %% ", hum);
    tft_write(110, 2, buf, COL_HUM, TFT_BLACK, 1);

    // 6. Advance Cursor
    cursor_x++;
}