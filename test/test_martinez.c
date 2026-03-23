#include "../src/automaton.h"
#include "tap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const int ETHER[] = {0, 0, 0, 1, 0, 0, 1, 1, 0, 1, 1, 1, 1, 1};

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

static void count_gliders(const int *cells, int w, int start, int end,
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
}

/*
 * Load Martinez's CTS-in-R110 initial condition from tmp/martinez_cells.h
 * and verify it evolves correctly.
 */
#include "../tmp/martinez_cells.h"

static void test_martinez_ether_stable(void) {
    /* The first ~2400 cells and last ~7000 cells should be pure ether.
     * Verify that these regions remain periodic after 7 generations. */
    int w = MARTINEZ_WIDTH;
    int *cells = malloc((size_t)w * sizeof(int));
    memcpy(cells, MARTINEZ_IC, (size_t)w * sizeof(int));

    Automaton *a = automaton_create_from_cells(cells, w);
    a->periodic = 0; /* Martinez IC uses zero-padded (semi-infinite) boundaries */

    /* Save initial ether regions */
    int *initial = malloc((size_t)w * sizeof(int));
    memcpy(initial, cells, (size_t)w * sizeof(int));

    for (int g = 0; g < 7; g++)
        automaton_step(a);

    /* Check cells 200-2000 (pure ether, away from left boundary) */
    int match = 1;
    for (int i = 200; i < 2000; i++) {
        if (a->cells[i] != initial[i]) {
            match = 0;
            fprintf(stderr, "# Mismatch at cell %d: got %d, expected %d\n",
                    i, a->cells[i], initial[i]);
            break;
        }
    }
    tap_ok(match, "Martinez IC: first 2000 cells stable after 7 gen");

    automaton_destroy(a);
    free(cells);
    free(initial);
}

static void test_martinez_glider_structure(void) {
    /* Count gliders in the initial condition */
    int w = MARTINEZ_WIDTH;
    int c2, eb, at;
    count_gliders(MARTINEZ_IC, w, 0, w, &c2, &eb, &at);
    fprintf(stderr, "# Martinez IC: %d cells, %d C2, %d Ebar, %d A-type\n",
            w, c2, eb, at);
    tap_ok(c2 > 0 || eb > 0, "Martinez IC contains gliders");
}

static void test_martinez_evolves(void) {
    /* Evolve for 1000 generations and check that the CTS data region
     * (roughly in the middle) shows activity -- phase transitions should
     * change as gliders move through the tape. */
    int w = MARTINEZ_WIDTH;
    int *cells = malloc((size_t)w * sizeof(int));
    memcpy(cells, MARTINEZ_IC, (size_t)w * sizeof(int));

    Automaton *a = automaton_create_from_cells(cells, w);
    a->periodic = 0;

    int c2_0, eb_0, at_0;
    count_gliders(a->cells, w, w / 4, 3 * w / 4, &c2_0, &eb_0, &at_0);

    /* Scan evolution at multiple points */
    int checkpoints[] = {1000, 5000, 10000, 20000};
    int gen = 0;
    for (int ci = 0; ci < 4; ci++) {
        while (gen < checkpoints[ci]) {
            automaton_step(a);
            gen++;
        }
        int c2_t, eb_t, at_t;
        count_gliders(a->cells, w, 1000, w - 1000, &c2_t, &eb_t, &at_t);
        fprintf(stderr, "#   gen %5d: %d C2, %d Eb, %d A (full scan)\n",
                gen, c2_t, eb_t, at_t);
    }

    int c2_1, eb_1, at_1;
    count_gliders(a->cells, w, w / 4, 3 * w / 4, &c2_1, &eb_1, &at_1);

    fprintf(stderr, "# Martinez IC initial: %d C2, %d Eb, %d A in middle\n",
            c2_0, eb_0, at_0);
    fprintf(stderr, "# Martinez IC final:   %d C2, %d Eb, %d A in middle\n",
            c2_1, eb_1, at_1);

    /* The glider counts should change as computation proceeds */
    int changed = (c2_1 != c2_0) || (eb_1 != eb_0) || (at_1 != at_0);
    tap_ok(changed, "Martinez IC shows dynamic activity after 2000 gen");

    automaton_destroy(a);
    free(cells);
}

int main(void) {
    tap_plan(3);

    test_martinez_glider_structure();
    test_martinez_ether_stable();
    test_martinez_evolves();

    return tap_finish();
}
