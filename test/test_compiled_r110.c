#include "../src/automaton.h"
#include "tap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Test a compiled CTS-to-R110 initial condition.
 *
 * Reads a comma-separated cell array from tmp/test_ic.csv,
 * runs it through our Rule 110 simulator, and verifies
 * the evolution shows computation activity.
 */

static const int ETHER[] = {0, 0, 0, 1, 0, 0, 1, 1, 0, 1, 1, 1, 1, 1};
/* Cook's ether (bgi) phase: {1,0,0,1,1,0,1,1,1,1,1,0,0,0} = our ether shifted by 3 */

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

static int *load_ic(const char *path, int *out_width) {
    FILE *f = fopen(path, "r");
    if (!f) {
        fprintf(stderr, "# Cannot open %s\n", path);
        *out_width = 0;
        return NULL;
    }

    int cap = 100000, len = 0;
    int *cells = malloc((size_t)cap * sizeof(int));
    int val;
    char sep;

    while (fscanf(f, "%d", &val) == 1) {
        if (len >= cap) {
            cap *= 2;
            cells = realloc(cells, (size_t)cap * sizeof(int));
        }
        cells[len++] = val;
        if (fscanf(f, "%c", &sep) != 1 || sep != ',')
            break;
    }

    fclose(f);
    *out_width = len;
    return cells;
}

static void test_compiled_ic(void) {
    int w = 0;
    int *cells = load_ic("tmp/test_ic.csv", &w);
    if (!cells || w == 0) {
        tap_ok(0, "loaded compiled IC");
        return;
    }

    fprintf(stderr, "# Loaded compiled IC: %d cells\n", w);
    tap_ok(w > 1000, "compiled IC has substantial size");

    /* Count initial gliders */
    int c2_0, eb_0, at_0;
    count_gliders(cells, w, 1000, w - 1000, &c2_0, &eb_0, &at_0);
    fprintf(stderr, "# Initial: %d C2, %d Eb, %d A-type\n", c2_0, eb_0, at_0);

    /* Save initial state for comparison */
    int *initial = malloc((size_t)w * sizeof(int));
    memcpy(initial, cells, (size_t)w * sizeof(int));

    Automaton *a = automaton_create_from_cells(cells, w);
    a->periodic = 0;

    /* Evolve with checkpoints */
    int checkpoints[] = {1000, 5000, 10000, 20000};
    int gen = 0;
    for (int ci = 0; ci < 4; ci++) {
        while (gen < checkpoints[ci]) {
            automaton_step(a);
            gen++;
        }
        int c2, eb, at;
        count_gliders(a->cells, w, 1000, w - 1000, &c2, &eb, &at);
        fprintf(stderr, "# gen %5d: %d C2, %d Eb, %d A-type\n",
                gen, c2, eb, at);
    }

    /* Count cell differences from initial */
    int diffs = 0;
    for (int i = 1000; i < w - 1000; i++) {
        if (a->cells[i] != initial[i])
            diffs++;
    }

    fprintf(stderr, "# Cell differences after %d gen: %d\n", gen, diffs);

    /* The IC should show dynamic activity (not just static ether) */
    tap_ok(diffs > 100, "compiled IC shows dynamic evolution after 20000 gen");

    automaton_destroy(a);
    free(cells);
    free(initial);
}

int main(void) {
    tap_plan(2);
    test_compiled_ic();
    return tap_finish();
}
