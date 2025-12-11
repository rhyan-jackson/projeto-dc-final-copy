#ifndef GRAPH
#define GRAPH

#include <stdint.h>

#include "tft.h"

// --- Visual Configuration ---
#define GRAPH_MARGIN_LEFT 25
#define GRAPH_MARGIN_BOTTOM 20
#define GRAPH_W (160 - GRAPH_MARGIN_LEFT - 5)   // Available drawing width
#define GRAPH_H (80 - GRAPH_MARGIN_BOTTOM - 5)  // Available drawing height

// Value Limits (0 to 100 degrees/percent)
#define VAL_MIN 0.0f
#define VAL_MAX 100.0f

// Graph Colors
#define COL_AXIS TFT_WHITE
#define COL_GRID 0x39E7  // Dark Grey
#define COL_TEMP TFT_RED
#define COL_HUM TFT_BLUE

/**
 * @brief Draws the static graph axes and labels.
 * * Should be called once during initialization or after a screen clear.
 * Resets the cursor position to 0.
 */
void graph_draw_axes(void);

/**
 * @brief Adds a new data point to the graph.
 * * Handles the "wrap-around" logic: if the cursor reaches the end
 * of the screen, it loops back to the start and clears the plot area.
 *
 * @param[in] temp Temperature value to plot.
 * @param[in] hum  Humidity value to plot.
 */
void graph_plot_point(float temp, float hum);

#endif