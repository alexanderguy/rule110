#include "automaton.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>

int rule110_apply(int left, int center, int right) {
    int index = (left << 2) | (center << 1) | right;
    return (0x6E >> index) & 1;
}

static void preset_single_right(Automaton *a) {
    a->cells[a->width - 1] = 1;
    a->ages[a->width - 1] = 1;
}

static void preset_single_center(Automaton *a) {
    int center = a->width / 2;
    a->cells[center] = 1;
    a->ages[center] = 1;
}

static void preset_random(Automaton *a) {
    srand((unsigned)time(NULL));
    for (int i = 0; i < a->width; i++) {
        a->cells[i] = rand() % 2;
        a->ages[i] = a->cells[i] ? 1 : 0;
    }
}

static void preset_ether(Automaton *a) {
    int pattern[] = {0, 0, 0, 1, 0, 0, 1, 1, 0, 1, 1, 1, 1, 1};
    int plen = 14;

    for (int i = 0; i < a->width; i++) {
        a->cells[i] = pattern[i % plen];
        a->ages[i] = a->cells[i] ? 1 : 0;
    }

    int center = a->width / 2;
    int start = center - 2;
    for (int i = 0; i < 5; i++) {
        int idx = start + i;
        if (idx >= 0 && idx < a->width) {
            a->cells[idx] = 0;
            a->ages[idx] = 0;
        }
    }
}

Automaton *automaton_create(int width, Preset preset) {
    Automaton *a = malloc(sizeof(Automaton));
    if (!a)
        return NULL;

    a->cells = calloc((size_t)width, sizeof(int));
    a->next = calloc((size_t)width, sizeof(int));
    a->ages = calloc((size_t)width, sizeof(int));
    a->width = width;
    a->generation = 0;
    a->periodic = 0;

    if (!a->cells || !a->next || !a->ages) {
        automaton_destroy(a);
        return NULL;
    }

    switch (preset) {
    case PRESET_SINGLE_RIGHT:
        preset_single_right(a);
        break;
    case PRESET_SINGLE_CENTER:
        preset_single_center(a);
        break;
    case PRESET_RANDOM:
        preset_random(a);
        break;
    case PRESET_ETHER:
        preset_ether(a);
        break;
    }

    return a;
}

Automaton *automaton_create_from_cells(const int *cells, int width) {
    Automaton *a = malloc(sizeof(Automaton));
    if (!a)
        return NULL;

    a->cells = malloc((size_t)width * sizeof(int));
    a->next = calloc((size_t)width, sizeof(int));
    a->ages = calloc((size_t)width, sizeof(int));
    a->width = width;
    a->generation = 0;
    a->periodic = 0;

    if (!a->cells || !a->next || !a->ages) {
        automaton_destroy(a);
        return NULL;
    }

    memcpy(a->cells, cells, (size_t)width * sizeof(int));
    for (int i = 0; i < width; i++)
        a->ages[i] = a->cells[i] ? 1 : 0;

    return a;
}

void automaton_step(Automaton *a) {
    for (int i = 0; i < a->width; i++) {
        int left, center, right;
        center = a->cells[i];
        if (a->periodic) {
            left = a->cells[(i - 1 + a->width) % a->width];
            right = a->cells[(i + 1) % a->width];
        } else {
            left = (i > 0) ? a->cells[i - 1] : 0;
            right = (i < a->width - 1) ? a->cells[i + 1] : 0;
        }
        a->next[i] = rule110_apply(left, center, right);
    }

    for (int i = 0; i < a->width; i++) {
        if (a->next[i]) {
            a->ages[i] = a->cells[i] ? a->ages[i] + 1 : 1;
        } else {
            a->ages[i] = 0;
        }
    }

    int *tmp = a->cells;
    a->cells = a->next;
    a->next = tmp;

    a->generation++;
}

void automaton_destroy(Automaton *a) {
    if (!a)
        return;
    free(a->cells);
    free(a->next);
    free(a->ages);
    free(a);
}
