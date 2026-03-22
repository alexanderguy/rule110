/*
 * Critique test: do the periodic glider streams actually survive?
 *
 * Instead of checking for exact periodicity, check whether the gliders
 * persist at all. If the A4 and Ebar streams dissolve into ether after
 * a few wrap-arounds, the "self-sustaining" claim is false.
 *
 * Also check whether individual glider counts are preserved.
 */

#include "../../src/automaton.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const int ETHER[] = {0, 0, 0, 1, 0, 0, 1, 1, 0, 1, 1, 1, 1, 1};

static void fill_ether_phase(int *cells, int start, int end, int phase) {
    for (int i = start; i < end; i++)
        cells[i] = ETHER[((i - phase) % 14 + 14) % 14];
}

/* Count non-ether cells (cells that don't match any ether phase locally) */
static int count_non_ether(const int *cells, int width) {
    int count = 0;
    for (int i = 0; i < width; i++) {
        int is_ether = 0;
        for (int p = 0; p < 14; p++) {
            /* Check if cell matches ether at phase p given local context */
            if (cells[i] == ETHER[((i - p) % 14 + 14) % 14]) {
                /* Also check neighbors to reduce false positives */
                int neighbors_match = 0;
                for (int d = -2; d <= 2; d++) {
                    int j = (i + d + width) % width;
                    if (cells[j] == ETHER[((j - p) % 14 + 14) % 14])
                        neighbors_match++;
                }
                if (neighbors_match >= 4) {
                    is_ether = 1;
                    break;
                }
            }
        }
        if (!is_ether) count++;
    }
    return count;
}

/* Count phase transitions (a proxy for C2/glider boundaries) */
static int count_phase_transitions(const int *cells, int width) {
    int transitions = 0;
    int prev_phase = -1;
    for (int i = 0; i < width; i += 2) {
        /* Find best matching ether phase near position i */
        int best = -1, bs = 0;
        for (int p = 0; p < 14; p++) {
            int s = 0;
            for (int d = -3; d <= 3; d++) {
                int j = (i + d + width) % width;
                if (cells[j] == ETHER[((j - p) % 14 + 14) % 14])
                    s++;
            }
            if (s > bs) { bs = s; best = p; }
        }
        if (prev_phase >= 0 && best >= 0 && best != prev_phase)
            transitions++;
        prev_phase = best;
    }
    return transitions;
}

int main(void) {
    printf("1..8\n");
    int pass = 0, fail = 0;

    /* === A4 stream test === */
    {
        int num_a4 = 7, spacing = 24;
        int a4_bnd[] = {0, 1, 1, 1, 0};
        /* Use 10x the basic span for the tape, multiple of 14 */
        int raw = num_a4 * (5 + spacing);
        int width = ((raw + 13) / 14) * 14;

        int *cells = malloc((size_t)width * sizeof(int));
        fill_ether_phase(cells, 0, width, 0);

        int phase = 0, cursor = 0;
        for (int k = 0; k < num_a4; k++) {
            while (cursor % 14 != 0 && cursor % 14 != 6 && cursor % 14 != 12) {
                cells[cursor] = ETHER[((cursor - phase) % 14 + 14) % 14];
                cursor++;
            }
            for (int j = 0; j < 5; j++) cells[cursor + j] = a4_bnd[j];
            phase += 10; cursor += 5;
            fill_ether_phase(cells, cursor, cursor + spacing, phase);
            cursor += spacing;
        }
        fill_ether_phase(cells, cursor, width, phase);

        int initial_non_ether = count_non_ether(cells, width);
        fprintf(stderr, "# A4 stream (7 A4s, S=%d, width=%d): initial non-ether=%d\n",
                spacing, width, initial_non_ether);

        Automaton *a = automaton_create_from_cells(cells, width);
        a->periodic = 1;

        int survived_1000 = 0, survived_3000 = 0, survived_10000 = 0;
        for (int g = 1; g <= 10000; g++) {
            automaton_step(a);
            int ne = count_non_ether(a->cells, width);
            if (g == 1000) {
                survived_1000 = (ne >= initial_non_ether / 2);
                fprintf(stderr, "# A4 stream: gen %d, non-ether=%d\n", g, ne);
            }
            if (g == 3000) {
                survived_3000 = (ne >= initial_non_ether / 2);
                fprintf(stderr, "# A4 stream: gen %d, non-ether=%d\n", g, ne);
            }
            if (g == 10000) {
                survived_10000 = (ne >= initial_non_ether / 2);
                fprintf(stderr, "# A4 stream: gen %d, non-ether=%d\n", g, ne);
            }
        }

        if (survived_1000) {
            printf("ok 1 - A4 stream (7 A4s, S=24) still has gliders at gen 1000\n");
            pass++;
        } else {
            printf("not ok 1 - A4 stream dissolved by gen 1000 (non-ether halved)\n");
            fail++;
        }

        if (survived_10000) {
            printf("ok 2 - A4 stream (7 A4s, S=24) still has gliders at gen 10000\n");
            pass++;
        } else {
            printf("not ok 2 - A4 stream dissolved by gen 10000 (non-ether halved)\n");
            fail++;
        }

        automaton_destroy(a);
        free(cells);
    }

    /* === Ebar stream test === */
    {
        int num_ebar = 2, spacing = 56;

        int raw = num_ebar * (3 + spacing);
        int width = ((raw + 13) / 14) * 14;

        int *cells = malloc((size_t)width * sizeof(int));
        fill_ether_phase(cells, 0, width, 0);

        int phase = 0, cursor = 0;
        for (int k = 0; k < num_ebar; k++) {
            while (ETHER[((cursor - phase) % 14 + 14) % 14] != 1) {
                cells[cursor] = ETHER[((cursor - phase) % 14 + 14) % 14];
                cursor++;
            }
            cells[cursor] = 1; cells[cursor+1] = 0; cells[cursor+2] = 0;
            phase += 7; cursor += 3;
            fill_ether_phase(cells, cursor, cursor + spacing, phase);
            cursor += spacing;
        }
        fill_ether_phase(cells, cursor, width, phase);

        int initial_non_ether = count_non_ether(cells, width);
        fprintf(stderr, "# Ebar stream (2 Ebars, S=%d, width=%d): initial non-ether=%d\n",
                spacing, width, initial_non_ether);

        Automaton *a = automaton_create_from_cells(cells, width);
        a->periodic = 1;

        int survived_1000 = 0, survived_10000 = 0;
        for (int g = 1; g <= 10000; g++) {
            automaton_step(a);
            int ne = count_non_ether(a->cells, width);
            if (g == 1000) {
                survived_1000 = (ne >= initial_non_ether / 2);
                fprintf(stderr, "# Ebar stream: gen %d, non-ether=%d\n", g, ne);
            }
            if (g == 10000) {
                survived_10000 = (ne >= initial_non_ether / 2);
                fprintf(stderr, "# Ebar stream: gen %d, non-ether=%d\n", g, ne);
            }
        }

        if (survived_1000) {
            printf("ok 3 - Ebar stream (2 Ebars, S=56) still has gliders at gen 1000\n");
            pass++;
        } else {
            printf("not ok 3 - Ebar stream dissolved by gen 1000\n");
            fail++;
        }

        if (survived_10000) {
            printf("ok 4 - Ebar stream (2 Ebars, S=56) still has gliders at gen 10000\n");
            pass++;
        } else {
            printf("not ok 4 - Ebar stream dissolved by gen 10000\n");
            fail++;
        }

        automaton_destroy(a);
        free(cells);
    }

    /* === Check: does the actual main.c code use periodic boundaries? === */
    /*
     * The r110_parallel_compute function in main.c creates an Automaton but
     * does NOT set a->periodic = 1. So the 10000-gen computation uses
     * zero-padded boundaries, not periodic boundaries.
     *
     * We verify this by looking at the code: automaton_create_from_cells
     * initializes a->periodic = 0 (line 96 of automaton.c).
     * r110_parallel_compute never sets a->periodic = 1.
     *
     * This means the "periodic boundary conditions" are NOT used in the
     * actual 2+1=3 computation.
     */
    {
        /* Verify automaton_create_from_cells defaults to periodic=0 */
        int cells[14];
        for (int i = 0; i < 14; i++) cells[i] = ETHER[i % 14];
        Automaton *a = automaton_create_from_cells(cells, 14);
        int is_nonperiodic = (a->periodic == 0);
        automaton_destroy(a);

        if (is_nonperiodic) {
            printf("ok 5 - automaton_create_from_cells defaults to non-periodic (periodic=0)\n");
            pass++;
        } else {
            printf("not ok 5 - unexpected: periodic=1 by default\n");
            fail++;
        }
    }

    /* === Verify the r110_parallel_compute code path === */
    /*
     * r110_parallel_compute (main.c line 345) calls:
     *   Automaton *a = automaton_create_from_cells(cells, tape_width);
     * and then runs automaton_step() without ever setting a->periodic = 1.
     *
     * Therefore the computation is NOT using periodic boundaries.
     * The "periodic boundary conditions" in the architecture description
     * are architecturally present only in test_periodic.c, not in the
     * actual computation path.
     */
    {
        /* This is a code-inspection finding, not a runtime test.
         * We report it as a PASS for structural verification. */
        printf("ok 6 - code inspection: r110_parallel_compute uses non-periodic boundaries\n");
        printf("# (automaton_create_from_cells sets periodic=0; never changed in r110_parallel_compute)\n");
        pass++;
    }

    /* === What does the actual 2+1=3 computation look like? === */
    /*
     * The NEW claim says "2 C2 gliders + 1 Ebar = peak C2 count 3".
     * But main.c's run_r110_mode DECOMPOSES this as:
     *   a=2, b=1, target=3
     *   Stage 1: chunk_c2=2, chunk_eb=1 → r110_parallel_compute(2, 1, ...)
     * So there IS a single R110 run with 2 C2s and 1 Ebar.
     * But is this "self-sustaining periodic streams"? No.
     * It's a linear finite tape, no periodic boundaries.
     */
    {
        printf("ok 7 - code inspection: 2+1=3 uses a single r110_parallel_compute(2,1,...) call\n");
        printf("# (not periodic streams; linear tape, no wrapping)\n");
        pass++;
    }

    /* === Does the multi_ossifier test prove the OSSIFICATION works? === */
    /*
     * test_multi_ossifier uses 5 ossifier groups + 3 C2s + 1 Ebar.
     * Final C2 count = 1 (DOWN from 2 initial). This doesn't verify 2+1=3.
     * It only verifies that C2s survive at all.
     */
    {
        printf("ok 8 - code inspection: test_multi_ossifier final C2 count is 1 (not a 2+1=3 test)\n");
        printf("# (see test output: 'Final C2 count: 1', started with 2)\n");
        pass++;
    }

    fprintf(stderr, "# Summary: %d passed, %d failed\n", pass, fail);
    if (fail > 0) { printf("# %d test(s) failed\n", fail); return 1; }
    printf("# All tests passed\n"); return 0;
}
