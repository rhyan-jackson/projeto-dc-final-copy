#ifndef GRAPH
#define GRAPH

#include <stdint.h>
#include "tft.h"

// --- Configurações Visuais (Baseado no teu código) ---
#define GRAPH_MARGIN_LEFT   25
#define GRAPH_MARGIN_BOTTOM 20
#define GRAPH_W            (160 - GRAPH_MARGIN_LEFT - 5) // Largura útil (160 é a largura do ecrã)
#define GRAPH_H            (80 - GRAPH_MARGIN_BOTTOM - 5) // Altura útil

// Limites dos valores (0 a 100ºC/%)
#define VAL_MIN 0.0f
#define VAL_MAX 100.0f

// Cores
#define COL_AXIS    TFT_WHITE
#define COL_GRID    0x39E7 // Cinza escuro
#define COL_TEMP    TFT_RED
#define COL_HUM     TFT_BLUE

/**
 * @brief Desenha os eixos e etiquetas (chamar uma vez no início ou ao limpar)
 */
void graph_draw_axes(void);

/**
 * @brief Adiciona um ponto ao gráfico.
 * Se chegar ao fim do ecrã, limpa a área de dados e volta ao início.
 */
void graph_plot_point(float temp, float hum);

#endif