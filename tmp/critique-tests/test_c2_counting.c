/*
 * Critique test: verify the count_c2_r110 function in main.c honestly counts
 * C2 gliders from the tape, and verify that the 2+1=3 result is genuine.
 *
 * The count_c2_r110 function detects phase transitions of magnitude +3 (mod 14)
 * between adjacent ether regions. This is the correct C2 signature.
 *
 * We test:
 * 1. count_c2_r110 correctly counts 0 C2s on pure ether
 * 2. count_c2_r110 correctly counts 1 C2 on a tape with one C2
 * 3. count_c2_r110 correctly counts 2 C2s on a tape with two C2s
 * 4. What does the actual evolution in r110_parallel_compute(2,1,...) produce?
 *    Do we get peak_c2=3 from the TAPE, or from counting loop iterations?
 */

#include "../../src/automaton.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const int ETHER[] = {0, 0, 0, 1, 0, 0, 1, 1, 0, 1, 1, 1, 1, 1};

static const struct { int pos_offset; int boundary; } C2_LOOKUP[14] = {
    {0, 1}, {1, 1}, {2, 1}, {0, 1}, {1, 1}, {2, 1}, {3, 1},
    {4, 1}, {0, 0}, {1, 0}, {2, 0}, {0, 0}, {0, 0}, {1, 0},
};

static void fe(int *c, int s, int e, int p) {
    for (int i = s; i < e; i++) c[i] = ETHER[((i-p)%14+14)%14];
}

static int place_c2(int *c, int *cur, int *ph, int w) {
    int lp = ((*ph)%14+14)%14, tgt = C2_LOOKUP[lp].pos_offset, bv = C2_LOOKUP[lp].boundary;
    while ((*cur%14+14)%14 != tgt) {
        if (*cur < w) c[*cur] = ETHER[((*cur-*ph)%14+14)%14];
        (*cur)++;
    }
    int pos = *cur;
    if (pos < w) c[pos] = bv;
    *ph += 3; (*cur)++;
    return pos;
}

/* This is the EXACT count_c2_r110 from main.c */
static int best_phase_r110(const int *c, int center, int w) {
    int best = -1, bs = 0;
    for (int p = 0; p < 14; p++) {
        int s = 0;
        for (int d = -7; d <= 7; d++) {
            int i = center + d;
            if (i >= 0 && i < w && c[i] == ETHER[((i-p)%14+14)%14]) s++;
        }
        if (s > bs) { bs = s; best = p; }
    }
    return best;
}

static int count_c2_r110(const int *cells, int w, int start, int end) {
    int count = 0, prev = -1, last = -100;
    for (int i = start; i < end; i += 2) {
        int ph = best_phase_r110(cells, i, w);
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
    printf("1..6\n");
    int pass = 0, fail = 0;

    int w = 50000;
    int margin = 5000;

    /* Test 1: pure ether has 0 C2s */
    {
        int *c = malloc((size_t)w * sizeof(int));
        fe(c, 0, w, 0);
        int n = count_c2_r110(c, w, margin, w - margin);
        fprintf(stderr, "# Pure ether: count_c2=%d (expected 0)\n", n);
        if (n == 0) { printf("ok 1 - pure ether counted as 0 C2s\n"); pass++; }
        else { printf("not ok 1 - pure ether counted as %d C2s (expected 0)\n", n); fail++; }
        free(c);
    }

    /* Test 2: one C2 gives count=1 */
    {
        int *c = malloc((size_t)w * sizeof(int));
        fe(c, 0, w, 0);
        int phase = 0, cursor = margin + 1000;
        place_c2(c, &cursor, &phase, w);
        fe(c, cursor, w, phase);

        int n = count_c2_r110(c, w, margin, w - margin);
        fprintf(stderr, "# One C2: count_c2=%d (expected 1)\n", n);
        if (n == 1) { printf("ok 2 - one C2 counted correctly\n"); pass++; }
        else { printf("not ok 2 - one C2 counted as %d (expected 1)\n", n); fail++; }
        free(c);
    }

    /* Test 3: two C2s give count=2 */
    {
        int *c = malloc((size_t)w * sizeof(int));
        fe(c, 0, w, 0);
        int phase = 0, cursor = margin + 1000;
        place_c2(c, &cursor, &phase, w);
        fe(c, cursor, cursor + 100, phase);
        cursor += 100;
        place_c2(c, &cursor, &phase, w);
        fe(c, cursor, w, phase);

        int n = count_c2_r110(c, w, margin, w - margin);
        fprintf(stderr, "# Two C2s: count_c2=%d (expected 2)\n", n);
        if (n == 2) { printf("ok 3 - two C2s counted correctly\n"); pass++; }
        else { printf("not ok 3 - two C2s counted as %d (expected 2)\n", n); fail++; }
        free(c);
    }

    /* Test 4: the ACTUAL 2+1=3 tape from r110_parallel_compute(2,1,...) */
    /*
     * We replicate the tape-building logic from r110_parallel_compute
     * with num_c2=2, num_ebars=1 to build the exact tape used for 2+1=3.
     * Then we evolve it for enough generations and check peak C2 count.
     */
    {
        int num_c2 = 2, num_ebars = 1;
        int a4_gap = 2000, ebar_gap = 8000, ossify_gap = 8000, crossing_gap = 100;

        int glider_space = num_ebars * (a4_gap + 10) + ossify_gap +
                           200 + num_ebars * (ebar_gap + 10) + 1000;
        int tape_margin = glider_space + 5000;
        int tape_width = tape_margin * 2 + glider_space;

        fprintf(stderr, "# Replicating r110_parallel_compute(2,1,...): tape_width=%d\n", tape_width);

        int *cells = malloc((size_t)tape_width * sizeof(int));

        /* Replicate fill_ether_r110 / place logic from main.c */
        int phase = 0, cursor = 0;
        fe(cells, 0, tape_margin, 0);
        cursor = tape_margin;

        /* 1 A4 ossifier */
        int a4b[] = {0, 1, 1, 1, 0};
        while (cursor % 14 != 0) {
            cells[cursor] = ETHER[((cursor-phase)%14+14)%14];
            cursor++;
        }
        for (int j = 0; j < 5; j++) cells[cursor+j] = a4b[j];
        phase += 10; cursor += 5;

        /* Gap to tape data */
        fe(cells, cursor, cursor + ossify_gap, phase);
        cursor += ossify_gap;

        /* 2 C2s */
        int first_c2 = -1;
        for (int i = 0; i < num_c2; i++) {
            int pos = place_c2(cells, &cursor, &phase, tape_width);
            if (first_c2 < 0) first_c2 = pos;
            if (i < num_c2 - 1) {
                fe(cells, cursor, cursor + 14, phase);
                cursor += 14;
            }
        }

        /* 1 Ebar */
        fe(cells, cursor, cursor + crossing_gap, phase);
        cursor += crossing_gap;
        while (ETHER[((cursor-phase)%14+14)%14] != 1) {
            cells[cursor] = ETHER[((cursor-phase)%14+14)%14];
            cursor++;
        }
        cells[cursor] = 1; cells[cursor+1] = 0; cells[cursor+2] = 0;
        phase += 7; cursor += 3;
        fe(cells, cursor, tape_width, phase);

        /* Auto-calculate generations (from main.c) */
        int auto_gens = (int)((cursor - first_c2) * 30.0 / 8.0) +
                        (int)((first_c2 - tape_margin) / 0.933) + 2000;
        int gens = auto_gens;

        fprintf(stderr, "# first_c2=%d, cursor=%d, auto_gens=%d\n", first_c2, cursor, gens);

        int n0 = count_c2_r110(cells, tape_width, tape_margin - 2000, tape_width - (tape_margin - 2000));
        fprintf(stderr, "# INITIAL C2 count: %d\n", n0);

        Automaton *a = automaton_create_from_cells(cells, tape_width);
        /* NOTE: a->periodic is NOT set to 1 here -- matching main.c exactly */

        int safe = tape_margin - 2000;
        int peak_c2 = 0;

        for (int g = 0; g < gens; g++) {
            automaton_step(a);
            if (g % 1000 == 0 && g >= 1000) {
                int c2_now = count_c2_r110(a->cells, tape_width, safe, tape_width - safe);
                if (c2_now > peak_c2) peak_c2 = c2_now;
            }
        }
        int c2_final = count_c2_r110(a->cells, tape_width, safe, tape_width - safe);
        if (c2_final > peak_c2) peak_c2 = c2_final;

        fprintf(stderr, "# FINAL C2 count: %d, PEAK: %d\n", c2_final, peak_c2);

        if (n0 == 2) { printf("ok 4 - initial tape has 2 C2s (operand correct)\n"); pass++; }
        else { printf("not ok 4 - initial tape has %d C2s (expected 2)\n", n0); fail++; }

        /* Test 5: peak C2 = 3 (the claimed result) */
        if (peak_c2 == 3) { printf("ok 5 - peak C2 = 3 (2+1=3 result from tape scan)\n"); pass++; }
        else { printf("not ok 5 - peak C2 = %d (expected 3)\n", peak_c2); fail++; }

        automaton_destroy(a);
        free(cells);
    }

    /* Test 6: confirm periodic=0 throughout the 2+1=3 evolution */
    {
        /* The only way to confirm this test matches main.c exactly is to
         * check that automaton_create_from_cells sets periodic=0. */
        int dummy[14];
        for (int i = 0; i < 14; i++) dummy[i] = ETHER[i % 14];
        Automaton *a = automaton_create_from_cells(dummy, 14);
        int is_zero = (a->periodic == 0);
        automaton_destroy(a);

        if (is_zero) { printf("ok 6 - r110_parallel_compute uses zero-padded (non-periodic) boundaries\n"); pass++; }
        else { printf("not ok 6 - unexpected: periodic=1\n"); fail++; }
    }

    if (fail > 0) { printf("# %d test(s) failed\n", fail); return 1; }
    printf("# All tests passed\n"); return 0;
}
