#include "../src/automaton.h"
#include "tap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const int ETHER[] = {0, 0, 0, 1, 0, 0, 1, 1, 0, 1, 1, 1, 1, 1};

static const struct {
    int pos_offset;
    int boundary;
} C2_LOOKUP[14] = {
    {0, 1}, {1, 1}, {2, 1}, {0, 1}, {1, 1}, {2, 1}, {3, 1},
    {4, 1}, {0, 0}, {1, 0}, {2, 0}, {0, 0}, {0, 0}, {1, 0},
};

static void fill_ether(int *c, int s, int e, int p) {
    for (int i = s; i < e; i++)
        c[i] = ETHER[((i - p) % 14 + 14) % 14];
}

static int place_c2(int *c, int *cur, int *ph, int w) {
    int lp = ((*ph) % 14 + 14) % 14;
    int tgt = C2_LOOKUP[lp].pos_offset;
    int bv = C2_LOOKUP[lp].boundary;
    while ((*cur % 14 + 14) % 14 != tgt) {
        if (*cur < w)
            c[*cur] = ETHER[((*cur - *ph) % 14 + 14) % 14];
        (*cur)++;
    }
    int pos = *cur;
    if (pos < w)
        c[pos] = bv;
    *ph += 3;
    (*cur)++;
    return pos;
}

static int best_phase(const int *c, int center, int w) {
    int best = -1, bs = 0;
    for (int p = 0; p < 14; p++) {
        int s = 0;
        for (int d = -7; d <= 7; d++) {
            int i = center + d;
            if (i >= 0 && i < w && c[i] == ETHER[((i - p) % 14 + 14) % 14])
                s++;
        }
        if (s > bs) {
            bs = s;
            best = p;
        }
    }
    return best;
}

static void build_leader(int *c, int *cursor, int *phase, int w) {
    (void)w;
    int e4_bnd[] = {0, 0, 0, 0, 0, 1, 1, 0, 0};
    int e1_bnd[] = {0, 0, 0};

    /* First Ebar at gap=100 */
    fill_ether(c, *cursor, *cursor + 100, *phase);
    *cursor += 100;
    while (ETHER[((*cursor - *phase) % 14 + 14) % 14] != 1) {
        c[*cursor] = ETHER[((*cursor - *phase) % 14 + 14) % 14];
        (*cursor)++;
    }
    c[*cursor] = 1;
    c[*cursor + 1] = 0;
    c[*cursor + 2] = 0;
    *phase += 7;
    *cursor += 3;

    /* E4 at gap=100 from first Ebar */
    fill_ether(c, *cursor, *cursor + 100, *phase);
    *cursor += 100;
    for (int j = 0; j < 9; j++)
        c[*cursor + j] = e4_bnd[j];
    *phase += 1;
    *cursor += 9;

    /* E1 at gap=20 */
    fill_ether(c, *cursor, *cursor + 20, *phase);
    *cursor += 20;
    for (int j = 0; j < 3; j++)
        c[*cursor + j] = e1_bnd[j];
    *phase += 5;
    *cursor += 3;

    /* 5 Ebars at gap=50 */
    for (int k = 0; k < 5; k++) {
        fill_ether(c, *cursor, *cursor + 50, *phase);
        *cursor += 50;
        while (ETHER[((*cursor - *phase) % 14 + 14) % 14] != 1) {
            c[*cursor] = ETHER[((*cursor - *phase) % 14 + 14) % 14];
            (*cursor)++;
        }
        c[*cursor] = 1;
        c[*cursor + 1] = 0;
        c[*cursor + 2] = 0;
        *phase += 7;
        *cursor += 3;
    }
}

static int count_gliders(const int *cells, int w, int start, int end,
                          int *c2, int *eb, int *a_type) {
    *c2 = 0;
    *eb = 0;
    *a_type = 0;
    int prev = -1, last = -100;
    for (int i = start; i < end; i += 2) {
        int ph = best_phase(cells, i, w);
        if (prev >= 0 && ph >= 0 && ph != prev) {
            int d = ((ph - prev) % 14 + 14) % 14;
            if (d == 3 && i - last > 28) {
                (*c2)++;
                last = i;
            } else if (d == 7)
                (*eb)++;
            else if (d == 6 || d == 8)
                (*a_type)++;
        }
        prev = ph;
    }
    return *c2 + *eb + *a_type;
}

static void test_y_produces_acceptor(void) {
    int w = 40000, margin = 15000;
    int *cells = malloc((size_t)w * sizeof(int));
    int phase = 0, cursor = margin;
    fill_ether(cells, 0, cursor, phase);

    int y_spacings[] = {18, 18, 14};
    for (int i = 0; i < 4; i++) {
        place_c2(cells, &cursor, &phase, w);
        if (i < 3) {
            fill_ether(cells, cursor, cursor + y_spacings[i], phase);
            cursor += y_spacings[i];
        }
    }
    build_leader(cells, &cursor, &phase, w);
    fill_ether(cells, cursor, w, phase);

    Automaton *a = automaton_create_from_cells(cells, w);
    a->periodic = 1;
    for (int g = 0; g < 5000; g++)
        automaton_step(a);

    int c2, eb, at;
    count_gliders(a->cells, w, margin, w - margin, &c2, &eb, &at);

    fprintf(stderr, "# Y + leader: %d C2, %d Eb, %d A-type\n", c2, eb, at);
    tap_ok(at == 3, "Y tape character + leader produces 3 A-type (acceptor)");

    automaton_destroy(a);
    free(cells);
}

static void test_n_different_output(void) {
    int w = 40000, margin = 15000;
    int *cells = malloc((size_t)w * sizeof(int));
    int phase = 0, cursor = margin;
    fill_ether(cells, 0, cursor, phase);

    int n_spacings[] = {18, 10, 14};
    for (int i = 0; i < 4; i++) {
        place_c2(cells, &cursor, &phase, w);
        if (i < 3) {
            fill_ether(cells, cursor, cursor + n_spacings[i], phase);
            cursor += n_spacings[i];
        }
    }
    build_leader(cells, &cursor, &phase, w);
    fill_ether(cells, cursor, w, phase);

    Automaton *a = automaton_create_from_cells(cells, w);
    a->periodic = 1;
    for (int g = 0; g < 5000; g++)
        automaton_step(a);

    int c2, eb, at;
    count_gliders(a->cells, w, margin, w - margin, &c2, &eb, &at);

    fprintf(stderr, "# N + leader: %d C2, %d Eb, %d A-type\n", c2, eb, at);
    tap_ok(at != 3, "N tape character + leader produces different output than Y");

    automaton_destroy(a);
    free(cells);
}

int main(void) {
    tap_plan(2);

    test_y_produces_acceptor();
    test_n_different_output();

    return tap_finish();
}
