#include "../src/automaton.h"
#include "tap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Programmable single-tape R110 computation.
 *
 * Martinez's IC has the CTS initial data word at cells [52619-52788]
 * (170 cells). The rest of the IC encodes the CTS production rules
 * (A4 packages on the left) and the tape read/write machinery
 * (Ebar blocks on the right).
 *
 * By modifying ONLY the 170-cell CTS data word, we can run different
 * CTS programs on the same R110 machinery. If different data words
 * produce different evolved tape states, we've demonstrated
 * programmable computation.
 */

#include "../tmp/martinez_cells.h"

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

/* CTS data word location in Martinez's IC */
#define CTS_DATA_OFFSET 52619
#define CTS_DATA_LEN 170

/*
 * Run Martinez's IC with a modified CTS data word and return
 * the evolved tape's glider signature after N generations.
 */
static void run_variant(const int *data_word, int data_len,
                        int generations, int *out_c2, int *out_eb,
                        int *out_at, int *out_diffs) {
    int w = MARTINEZ_WIDTH;
    int *cells = malloc((size_t)w * sizeof(int));
    memcpy(cells, MARTINEZ_IC, (size_t)w * sizeof(int));

    /* Replace CTS data word */
    if (data_len <= CTS_DATA_LEN) {
        for (int i = 0; i < data_len; i++)
            cells[CTS_DATA_OFFSET + i] = data_word[i];
    }

    Automaton *a = automaton_create_from_cells(cells, w);
    a->periodic = 0;

    for (int g = 0; g < generations; g++)
        automaton_step(a);

    /* Measure glider signature in the active region */
    count_gliders(a->cells, w, 5000, 55000, out_c2, out_eb, out_at);

    /* Count cell differences from original IC evolution */
    *out_diffs = 0;
    for (int i = 5000; i < 55000; i++) {
        if (a->cells[i] != MARTINEZ_IC[i])
            (*out_diffs)++;
    }

    automaton_destroy(a);
    free(cells);
}

/*
 * Test: Different CTS data words produce different R110 evolutions.
 *
 * We run three variants:
 * A) Original Martinez data word (170 cells from the file)
 * B) All-zeros data word (empty CTS tape = halt immediately)
 * C) All-ones data word (every bit triggers production append)
 *
 * If A, B, C produce different glider signatures after evolution,
 * the R110 tape is genuinely computing different things based on
 * the input data.
 */
static void test_different_inputs(void) {
    int gens = 20000;

    /* Variant A: original data */
    int orig_data[CTS_DATA_LEN];
    memcpy(orig_data, &MARTINEZ_IC[CTS_DATA_OFFSET],
           (size_t)CTS_DATA_LEN * sizeof(int));

    int a_c2, a_eb, a_at, a_diffs;
    run_variant(orig_data, CTS_DATA_LEN, gens, &a_c2, &a_eb, &a_at, &a_diffs);
    fprintf(stderr, "# Variant A (original): %d C2, %d Eb, %d A, %d diffs\n",
            a_c2, a_eb, a_at, a_diffs);

    /* Variant B: all zeros */
    int zero_data[CTS_DATA_LEN];
    memset(zero_data, 0, sizeof(zero_data));
    /* But we need the ether pattern, not raw zeros. The CTS data region
     * uses Martinez's ether convention. An "empty" tape should be pure ether. */
    int ether_m[] = {1,1,1,1,1,0,0,0,1,0,0,1,1,0};
    /* Find the phase at the CTS data start */
    int phase = best_phase(MARTINEZ_IC, CTS_DATA_OFFSET, MARTINEZ_WIDTH);
    for (int i = 0; i < CTS_DATA_LEN; i++)
        zero_data[i] = ether_m[((i + phase) % 14 + 14) % 14];

    int b_c2, b_eb, b_at, b_diffs;
    run_variant(zero_data, CTS_DATA_LEN, gens, &b_c2, &b_eb, &b_at, &b_diffs);
    fprintf(stderr, "# Variant B (ether):    %d C2, %d Eb, %d A, %d diffs\n",
            b_c2, b_eb, b_at, b_diffs);

    /* Variant C: inverted data (flip every bit in the CTS data) */
    int inv_data[CTS_DATA_LEN];
    for (int i = 0; i < CTS_DATA_LEN; i++)
        inv_data[i] = 1 - orig_data[i];

    int c_c2, c_eb, c_at, c_diffs;
    run_variant(inv_data, CTS_DATA_LEN, gens, &c_c2, &c_eb, &c_at, &c_diffs);
    fprintf(stderr, "# Variant C (inverted): %d C2, %d Eb, %d A, %d diffs\n",
            c_c2, c_eb, c_at, c_diffs);

    /* All three should produce different glider signatures */
    int ab_diff = (a_c2 != b_c2) || (a_eb != b_eb) || (a_at != b_at);
    int ac_diff = (a_c2 != c_c2) || (a_eb != c_eb) || (a_at != c_at);
    int bc_diff = (b_c2 != c_c2) || (b_eb != c_eb) || (b_at != c_at);

    fprintf(stderr, "# A vs B different: %s\n", ab_diff ? "YES" : "no");
    fprintf(stderr, "# A vs C different: %s\n", ac_diff ? "YES" : "no");
    fprintf(stderr, "# B vs C different: %s\n", bc_diff ? "YES" : "no");

    tap_ok(ab_diff && ac_diff,
           "different CTS data words produce different R110 evolutions");
}

/*
 * Test: Compare evolved cell states directly.
 * Rather than just glider counts, compare actual cell arrays
 * to verify the physics diverged.
 */
static void test_physical_divergence(void) {
    int gens = 20000;
    int w = MARTINEZ_WIDTH;

    /* Run original */
    int *cells_a = malloc((size_t)w * sizeof(int));
    memcpy(cells_a, MARTINEZ_IC, (size_t)w * sizeof(int));
    Automaton *a = automaton_create_from_cells(cells_a, w);
    a->periodic = 0;
    for (int g = 0; g < gens; g++)
        automaton_step(a);

    /* Run with modified data: shift the CTS data by one position
     * (equivalent to deleting the first bit -- one CTS step) */
    int *cells_b = malloc((size_t)w * sizeof(int));
    memcpy(cells_b, MARTINEZ_IC, (size_t)w * sizeof(int));
    /* Shift data left by one cell */
    for (int i = 0; i < CTS_DATA_LEN - 1; i++)
        cells_b[CTS_DATA_OFFSET + i] = MARTINEZ_IC[CTS_DATA_OFFSET + i + 1];
    cells_b[CTS_DATA_OFFSET + CTS_DATA_LEN - 1] = 0;

    Automaton *b = automaton_create_from_cells(cells_b, w);
    b->periodic = 0;
    for (int g = 0; g < gens; g++)
        automaton_step(b);

    /* Count cell differences in the active region */
    int diffs = 0;
    for (int i = 5000; i < 55000; i++) {
        if (a->cells[i] != b->cells[i])
            diffs++;
    }

    fprintf(stderr, "# Original vs shifted-by-1: %d cell differences "
                    "in active region after %d gen\n", diffs, gens);

    tap_ok(diffs > 500,
           "shifting CTS data by 1 bit produces > 500 cell differences");

    automaton_destroy(a);
    automaton_destroy(b);
    free(cells_a);
    free(cells_b);
}

int main(void) {
    tap_plan(2);

    test_different_inputs();
    test_physical_divergence();

    return tap_finish();
}
