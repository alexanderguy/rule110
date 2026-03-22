#include "../src/automaton.h"
#include "tap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Test that Rule 110 autonomously performs the CTS "append" operation.
 *
 * Layout: [margin] [A4 ossifier] [10000 ether] [C2] [100 ether] [Ebar] [margin]
 *
 * The Ebar crosses the C2 (TRUE crossing at gap=100, C2 recreated at
 * same position), continues left, hits the A4 ossifier which converts
 * it into a new C2. After enough generations, we should have 2 C2s
 * where we started with 1.
 *
 * This is the CTS operation: tape [1] with production [1] → tape [1,1].
 */

static const int ETHER[] = {0, 0, 0, 1, 0, 0, 1, 1, 0, 1, 1, 1, 1, 1};

static const struct {
    int pos_offset;
    int boundary;
} C2_LOOKUP[14] = {
    {0, 1}, {1, 1}, {2, 1}, {0, 1}, {1, 1}, {2, 1}, {3, 1},
    {4, 1}, {0, 0}, {1, 0}, {2, 0}, {0, 0}, {0, 0}, {1, 0},
};

static void fill_ether(int *cells, int start, int end, int phase) {
    for (int i = start; i < end; i++)
        cells[i] = ETHER[((i - phase) % 14 + 14) % 14];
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

static int count_c2(const int *cells, int w, int start, int end) {
    int count = 0, prev = -1, last = -100;
    for (int i = start; i < end; i += 2) {
        int ph = best_phase(cells, i, w);
        if (prev >= 0 && ph >= 0 && ph != prev) {
            int d = ((ph - prev) % 14 + 14) % 14;
            if (d == 3 && i - last > 28) {
                count++;
                last = i;
            }
        }
        prev = ph;
    }
    return count;
}

int main(void) {
    tap_plan(2);

    int w = 50000;
    int margin = 15000;
    int *c = malloc((size_t)w * sizeof(int));
    int phase = 0, cursor = 0;

    fill_ether(c, 0, margin, 0);
    cursor = margin;

    /* A4 ossifier */
    while (cursor % 14 != 0) {
        c[cursor] = ETHER[((cursor - phase) % 14 + 14) % 14];
        cursor++;
    }
    int a4_bnd[] = {0, 1, 1, 1, 0};
    for (int i = 0; i < 5; i++)
        c[cursor + i] = a4_bnd[i];
    phase += 10;
    cursor += 5;

    /* 10000 cells to tape */
    fill_ether(c, cursor, cursor + 10000, phase);
    cursor += 10000;

    /* C2 tape data */
    int c2_pos = place_c2(c, &cursor, &phase, w);

    /* TRUE crossing gap = 100 */
    fill_ether(c, cursor, cursor + 100, phase);
    cursor += 100;

    /* Ebar */
    while (ETHER[((cursor - phase) % 14 + 14) % 14] != 1) {
        c[cursor] = ETHER[((cursor - phase) % 14 + 14) % 14];
        cursor++;
    }
    c[cursor] = 1;
    c[cursor + 1] = 0;
    c[cursor + 2] = 0;
    phase += 7;
    cursor += 3;
    fill_ether(c, cursor, w, phase);

    int safe = 13000;
    int n0 = count_c2(c, w, safe, w - safe);
    fprintf(stderr, "# C2@%d, gap=100 (true crossing)\n", c2_pos);
    fprintf(stderr, "# BEFORE evolution: %d C2\n", n0);

    tap_ok(n0 == 1, "initial tape has exactly 1 C2");

    /* Run 12000 generations */
    Automaton *a = automaton_create_from_cells(c, w);
    for (int g = 0; g < 12000; g++)
        automaton_step(a);

    int n1 = count_c2(a->cells, w, safe, w - safe);
    fprintf(stderr, "# AFTER 12000 gen: %d C2\n", n1);

    if (n1 > n0)
        fprintf(stderr, "# *** RULE 110 COMPUTED: %d C2 → %d C2 ***\n", n0, n1);

    tap_ok(n1 >= 2, "Rule 110 autonomously appended a C2 (1 → 2)");

    automaton_destroy(a);
    free(c);
    return tap_finish();
}
