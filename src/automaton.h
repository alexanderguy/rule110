#ifndef AUTOMATON_H
#define AUTOMATON_H

typedef struct {
    int *cells;
    int *next;
    int *ages;
    int width;
    int generation;
    int periodic; /* 1 = wrap boundaries, 0 = zero-padded */
} Automaton;

typedef enum {
    PRESET_SINGLE_RIGHT,
    PRESET_SINGLE_CENTER,
    PRESET_RANDOM,
    PRESET_ETHER,
} Preset;

int rule110_apply(int left, int center, int right);

Automaton *automaton_create(int width, Preset preset);
Automaton *automaton_create_from_cells(const int *cells, int width);
void automaton_step(Automaton *a);
void automaton_destroy(Automaton *a);

#endif
