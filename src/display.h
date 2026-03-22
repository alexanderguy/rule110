#ifndef DISPLAY_H
#define DISPLAY_H

#include "automaton.h"

typedef enum {
    MODE_SIMPLE,
    MODE_HALFBLOCK,
    MODE_BRAILLE,
} DisplayMode;

typedef struct {
    DisplayMode mode;
    int color;
    int width;
    int *buf_cells;
    int *buf_ages;
    int buf_rows;
    int buf_capacity;
} Display;

Display *display_create(DisplayMode mode, int color, int width);
void display_push_generation(Display *d, const int *cells, const int *ages, int width);
void display_flush(Display *d);
void display_destroy(Display *d);

#endif
