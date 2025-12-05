#include "graph.h"
#include <math.h>
#include <stdio.h> // <--- Necessário para snprintf

// Cursor atual (posição X)
static uint16_t cursor_x = 0;

// --- Função Auxiliar: Converter Valor para Pixel Y ---
static uint16_t map_val_to_y(float val) {
    if (val > VAL_MAX) val = VAL_MAX;
    if (val < VAL_MIN) val = VAL_MIN;

    float ratio = (val - VAL_MIN) / (VAL_MAX - VAL_MIN);
    uint16_t pixel_h = (uint16_t)(ratio * GRAPH_H);
    uint16_t y_base = 80 - GRAPH_MARGIN_BOTTOM; 

    return y_base - pixel_h;
}

// --- Funções Públicas ---

void graph_draw_axes(void) {
    tft_fill_screen(TFT_BLACK);

    // Eixos
    tft_fill_rect(GRAPH_MARGIN_LEFT, 5, 1, 80 - GRAPH_MARGIN_BOTTOM, COL_AXIS);
    tft_fill_rect(GRAPH_MARGIN_LEFT, 80 - GRAPH_MARGIN_BOTTOM, GRAPH_W, 1, COL_AXIS);

    // Etiquetas dos Eixos
    tft_write(0, 5, "100", TFT_YELLOW, TFT_BLACK, 1);
    tft_write(5, 80 - 15, "0", TFT_YELLOW, TFT_BLACK, 1);
    
    // Legendas fixas (T e H) para saber qual é qual
    tft_write(30, 2, "T:", COL_TEMP, TFT_BLACK, 1); // Vermelho
    tft_write(95, 2, "H:", COL_HUM, TFT_BLACK, 1);  // Azul

    cursor_x = 0;
}

void graph_plot_point(float temp, float hum) {
    // 1. Verifica se chegou ao fim do gráfico (Wrap around)
    if (cursor_x >= GRAPH_W) {
        // Limpa a área dos dados quando volta ao início
        // Nota: Ajustei o Y para 6 (logo abaixo do eixo superior) para limpar tudo
        tft_fill_rect(GRAPH_MARGIN_LEFT + 1, 6, GRAPH_W, 80 - GRAPH_MARGIN_BOTTOM - 6, TFT_BLACK);
        cursor_x = 0; 
    }

    // 2. Calcula Posições
    uint16_t px = GRAPH_MARGIN_LEFT + 1 + cursor_x;
    uint16_t py_temp = map_val_to_y(temp);
    uint16_t py_hum = map_val_to_y(hum);

    // --- CORREÇÃO AQUI ---
    // Antes de desenhar os pontos, LIMPA a coluna atual (apaga a linha branca anterior)
    // Pintamos uma linha vertical preta de 1 pixel de largura na posição atual
    tft_fill_rect(px, 6, 1, 80 - GRAPH_MARGIN_BOTTOM - 6, TFT_BLACK);
    // ---------------------

    // 3. Desenha os pontos (Gráfico)
    tft_pixel(px, py_temp, COL_TEMP); 
    tft_pixel(px, py_hum, COL_HUM);  

    // --- ATUALIZA OS VALORES NUMÉRICOS NO TOPO ---
    char buf[16];

    // Temperatura
    snprintf(buf, sizeof(buf), "%.1f C ", temp);
    tft_write(45, 2, buf, COL_TEMP, TFT_BLACK, 1);

    // Humidade
    snprintf(buf, sizeof(buf), "%.1f %% ", hum);
    tft_write(110, 2, buf, COL_HUM, TFT_BLACK, 1);

    // 5. Avança o cursor
    cursor_x++;
}
