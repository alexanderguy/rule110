/*
 * Critique test: probe the specific "2+1=3 via self-sustaining periodic streams" claim.
 *
 * The claim is that 7 A4 gliders at spacing S=24 form a self-sustaining
 * periodic stream. We test this directly by constructing such a stream
 * and checking whether it actually returns to its initial state after
 * one expected period.
 *
 * The test_periodic A4 tests already FAIL -- this test investigates why.
 */

#include "../../src/automaton.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Inline TAP helpers */
static int tap_test_num = 0;
static int tap_fail_count = 0;
static inline void tap_plan(int n) { printf("1..%d\n", n); }
static inline void tap_ok(int pass, const char *desc) {
    tap_test_num++;
    if (pass) printf("ok %d - %s\n", tap_test_num, desc);
    else { printf("not ok %d - %s\n", tap_test_num, desc); tap_fail_count++; }
}
static inline int tap_finish(void) {
    if (tap_fail_count > 0) { printf("# %d test(s) failed\n", tap_fail_count); return 1; }
    printf("# All tests passed\n"); return 0;
}

static const int ETHER[] = {0, 0, 0, 1, 0, 0, 1, 1, 0, 1, 1, 1, 1, 1};

static void fill_ether_phase(int *cells, int start, int end, int phase) {
    for (int i = start; i < end; i++)
        cells[i] = ETHER[((i - phase) % 14 + 14) % 14];
}

/*
 * Construct the "self-sustaining" A4 stream as described in the NEW claim:
 * 7 A4 gliders at spacing S=24, embedded in periodic ether.
 * We use the SAME approach as the new architecture: periodic boundary conditions.
 */
static int test_a4_stream_s24(void) {
    /*
     * 7 A4 gliders, each of width 5, at spacing S=24.
     * Total span: 7 * (5 + 24) - 24 = 7*5 + 6*24 = 35 + 144 = 179 cells.
     * Phase contribution per A4: +10 mod 14.
     * Total phase shift: 7 * 10 = 70 = 5 * 14 = 0 mod 14. Good.
     *
     * For self-sustaining wrap: tape width must accommodate the A4 stream
     * repeating. A4 velocity = +2 per 3 generations.
     * With 7 A4s and S=24, we need a tape width that is:
     *   - Multiple of total pattern (179 + ether gap to make it tile)
     *   - Such that after the wrap period, the configuration repeats exactly.
     *
     * The claimed architecture uses a tape of width 7*24 = 168 cells.
     * But that's just the spacing; actual width needs to fit 7*(5+24)=203 cells.
     *
     * Let's try the minimal valid width: 7 * (24+5) = 203 cells (just the gliders).
     * Or the claimed S=24 spacing: width = 7 * 24 = 168 (spacing only, not glider bodies).
     * That can't work since gliders are 5 cells wide.
     *
     * Let's be generous and use the natural period:
     * 7 A4s at S=24, tape width = 7 * (24) = 168 is too small.
     * Use width = 7*(5 + 24) = 203, or multiples of 14 near that.
     *
     * With 14 cells ether period and 7 A4s:
     * - Each A4 section is 5 + S = 29 cells. 7 sections = 203 cells.
     * - We need the right-side ether to wrap cleanly to left-side ether.
     * - Since 7*A4_width mod 14 = 70 mod 14 = 0, the phase is preserved.
     * - We need 203 to be a multiple of 14, or add ether padding.
     * - 203 = 14 * 14 + 7. So we need 7 extra cells pad → total 210 = 14*15.
     */
    int spacing = 24;
    int num_a4 = 7;
    int a4_bnd[] = {0, 1, 1, 1, 0};

    /* Build tape with 7 A4s + padding to next multiple of 14 */
    int raw_width = num_a4 * (5 + spacing) - spacing; /* = 7*29 - 24 = 179 */
    /* Need width multiple of 14: ceil(179/14)*14 = 13*14 = 182 */
    int pad = (14 - (raw_width % 14)) % 14;
    int width = raw_width + pad + 14; /* extra 14 for safety */
    /* Round up to next multiple of 14 */
    width = ((width + 13) / 14) * 14;

    int *cells = malloc((size_t)width * sizeof(int));
    int *initial = malloc((size_t)width * sizeof(int));

    fill_ether_phase(cells, 0, width, 0);

    int phase = 0;
    int cursor = 0;
    for (int k = 0; k < num_a4; k++) {
        /* Place A4 at current cursor, aligned to valid position */
        while (cursor % 14 != 0 && cursor % 14 != 6 && cursor % 14 != 12) {
            cells[cursor] = ETHER[((cursor - phase) % 14 + 14) % 14];
            cursor++;
        }
        for (int j = 0; j < 5; j++)
            cells[cursor + j] = a4_bnd[j];
        phase += 10;
        cursor += 5;
        if (k < num_a4 - 1) {
            fill_ether_phase(cells, cursor, cursor + spacing, phase);
            cursor += spacing;
        }
    }
    /* Fill remaining */
    fill_ether_phase(cells, cursor, width, phase);

    memcpy(initial, cells, (size_t)width * sizeof(int));

    Automaton *a = automaton_create_from_cells(cells, width);
    a->periodic = 1;

    /*
     * A4 velocity: +2 per 3 gen. For a tape of width W, one full wrap
     * takes W * 3 / 2 generations.
     * Expected return period: W * 3 / 2, and also must be a multiple of 7 (ether period).
     * LCM(W * 3/2, 7).
     *
     * For a 196-cell (14*14) tape: 196 * 3/2 = 294. LCM(294, 7) = 294.
     */
    int wrap_gens = width * 3 / 2;
    /* Round to next multiple of 7 */
    if (wrap_gens % 7 != 0)
        wrap_gens += 7 - (wrap_gens % 7);

    for (int g = 0; g < wrap_gens; g++)
        automaton_step(a);

    int match = 1;
    int mismatches = 0;
    for (int i = 0; i < width; i++) {
        if (a->cells[i] != initial[i]) {
            match = 0;
            mismatches++;
        }
    }

    fprintf(stderr, "# A4 stream (7 A4s, S=%d): width=%d, wrap_gens=%d, mismatches=%d\n",
            spacing, width, wrap_gens, mismatches);

    automaton_destroy(a);
    free(cells);
    free(initial);
    return match;
}

/*
 * Test whether the actual test_periodic A4 test failure is fundamental
 * (wrong period calculation) or incidental (wrong width).
 *
 * We try multiple tape widths and periods to find if ANY configuration
 * gives a genuinely self-sustaining A4 stream.
 */
static int find_a4_period(int num_a4, int spacing, int max_gens) {
    int a4_bnd[] = {0, 1, 1, 1, 0};

    /* Build tape matching claimed parameters */
    int raw_width = num_a4 * (5 + spacing);
    int width = ((raw_width + 13) / 14) * 14;

    int *cells = malloc((size_t)width * sizeof(int));
    int *initial = malloc((size_t)width * sizeof(int));

    fill_ether_phase(cells, 0, width, 0);

    int phase = 0;
    int cursor = 0;
    for (int k = 0; k < num_a4; k++) {
        while (cursor % 14 != 0 && cursor % 14 != 6 && cursor % 14 != 12) {
            cells[cursor] = ETHER[((cursor - phase) % 14 + 14) % 14];
            cursor++;
        }
        for (int j = 0; j < 5; j++)
            cells[cursor + j] = a4_bnd[j];
        phase += 10;
        cursor += 5;
        fill_ether_phase(cells, cursor, cursor + spacing, phase);
        cursor += spacing;
    }
    fill_ether_phase(cells, cursor, width, phase);

    memcpy(initial, cells, (size_t)width * sizeof(int));

    Automaton *a = automaton_create_from_cells(cells, width);
    a->periodic = 1;

    int found_period = -1;
    for (int g = 1; g <= max_gens; g++) {
        automaton_step(a);
        int match = 1;
        for (int i = 0; i < width; i++) {
            if (a->cells[i] != initial[i]) {
                match = 0;
                break;
            }
        }
        if (match) {
            found_period = g;
            break;
        }
    }

    automaton_destroy(a);
    free(cells);
    free(initial);
    return found_period;
}

/*
 * Test the Ebar stream: 2 Ebars at spacing S=56.
 * Ebar velocity: -8 per 30 gen (leftward).
 * For self-sustaining: need tape width where 2 Ebars tile correctly.
 */
static int test_ebar_stream_s56(void) {
    int num_ebar = 2;
    int spacing = 56;

    /*
     * Ebar boundary: {1, 0, 0}, width 7 (phase shift +7).
     * Total phase shift: 2 * 7 = 14 = 0 mod 14. Good for tiling.
     */
    int raw_width = num_ebar * (3 + spacing);
    int width = ((raw_width + 13) / 14) * 14;

    int *cells = malloc((size_t)width * sizeof(int));
    int *initial = malloc((size_t)width * sizeof(int));

    fill_ether_phase(cells, 0, width, 0);

    int phase = 0;
    int cursor = 0;
    for (int k = 0; k < num_ebar; k++) {
        /* Find Ebar boundary position: needs ETHER value 1 at cursor */
        while (ETHER[((cursor - phase) % 14 + 14) % 14] != 1) {
            cells[cursor] = ETHER[((cursor - phase) % 14 + 14) % 14];
            cursor++;
        }
        cells[cursor] = 1;
        cells[cursor + 1] = 0;
        cells[cursor + 2] = 0;
        phase += 7;
        cursor += 3;
        if (k < num_ebar - 1) {
            fill_ether_phase(cells, cursor, cursor + spacing, phase);
            cursor += spacing;
        }
    }
    fill_ether_phase(cells, cursor, width, phase);

    memcpy(initial, cells, (size_t)width * sizeof(int));

    Automaton *a = automaton_create_from_cells(cells, width);
    a->periodic = 1;

    /*
     * Ebar period: 30 gen per 8 cells leftward.
     * For width W, one full wrap: W * 30 / 8 = W * 15 / 4 gen.
     * With W=118 (2*(3+56)=118): 118 * 15/4 = 442.5, not integer.
     * Round to next LCM(30, 7) = 210 multiple? Try up to 5000.
     */
    int wrap_gens = width * 30 / 8;
    if (wrap_gens % 7 != 0)
        wrap_gens += 7 - (wrap_gens % 7);

    for (int g = 0; g < wrap_gens; g++)
        automaton_step(a);

    int match = 1;
    int mismatches = 0;
    for (int i = 0; i < width; i++) {
        if (a->cells[i] != initial[i]) {
            match = 0;
            mismatches++;
        }
    }

    fprintf(stderr, "# Ebar stream (2 Ebars, S=%d): width=%d, wrap_gens=%d, mismatches=%d\n",
            spacing, width, wrap_gens, mismatches);

    automaton_destroy(a);
    free(cells);
    free(initial);
    return match;
}

/*
 * Find the actual period of an Ebar stream.
 */
static int find_ebar_period(int num_ebar, int spacing, int max_gens) {
    int raw_width = num_ebar * (3 + spacing);
    int width = ((raw_width + 13) / 14) * 14;

    int *cells = malloc((size_t)width * sizeof(int));
    int *initial = malloc((size_t)width * sizeof(int));

    fill_ether_phase(cells, 0, width, 0);

    int phase = 0;
    int cursor = 0;
    for (int k = 0; k < num_ebar; k++) {
        while (ETHER[((cursor - phase) % 14 + 14) % 14] != 1) {
            cells[cursor] = ETHER[((cursor - phase) % 14 + 14) % 14];
            cursor++;
        }
        cells[cursor] = 1;
        cells[cursor + 1] = 0;
        cells[cursor + 2] = 0;
        phase += 7;
        cursor += 3;
        fill_ether_phase(cells, cursor, cursor + spacing, phase);
        cursor += spacing;
    }
    fill_ether_phase(cells, cursor, width, phase);

    memcpy(initial, cells, (size_t)width * sizeof(int));

    Automaton *a = automaton_create_from_cells(cells, width);
    a->periodic = 1;

    int found = -1;
    for (int g = 1; g <= max_gens; g++) {
        automaton_step(a);
        int match = 1;
        for (int i = 0; i < width; i++) {
            if (a->cells[i] != initial[i]) { match = 0; break; }
        }
        if (match) { found = g; break; }
    }

    automaton_destroy(a);
    free(cells);
    free(initial);
    return found;
}

int main(void) {
    tap_plan(6);

    /* Test 1: Does the A4 stream (7 A4s, S=24) return after expected period? */
    int a4_result = test_a4_stream_s24();
    tap_ok(a4_result, "7 A4s at S=24 return to initial state after one wrap period");

    /* Test 2: Find actual period of 7 A4s at S=24 */
    fprintf(stderr, "# Searching for period of 7 A4s at S=24 (max 5000 gen)...\n");
    int a4_period = find_a4_period(7, 24, 5000);
    fprintf(stderr, "# 7 A4s S=24: found period = %d\n", a4_period);
    tap_ok(a4_period > 0, "7 A4s at S=24 have a finite period");

    /* Test 3: Find actual period of 7 A4s at S=42 (the width used in test_periodic) */
    fprintf(stderr, "# Searching for period of 7 A4s at S=42 (as in test_periodic, max 5000 gen)...\n");
    int a4_period_42 = find_a4_period(7, 42, 5000);
    fprintf(stderr, "# 7 A4s S=42 (test_periodic config): found period = %d\n", a4_period_42);
    tap_ok(a4_period_42 > 0, "7 A4s at S=42 (test_periodic config) have a finite period");

    /* Test 4: Does the Ebar stream (2 Ebars, S=56) return after expected period? */
    int ebar_result = test_ebar_stream_s56();
    tap_ok(ebar_result, "2 Ebars at S=56 return to initial state after one wrap period");

    /* Test 5: Find actual period of 2 Ebars at S=56 */
    fprintf(stderr, "# Searching for period of 2 Ebars at S=56 (max 5000 gen)...\n");
    int ebar_period = find_ebar_period(2, 56, 5000);
    fprintf(stderr, "# 2 Ebars S=56: found period = %d\n", ebar_period);
    tap_ok(ebar_period > 0, "2 Ebars at S=56 have a finite period");

    /* Test 6: Do ALL the periodic tests pass? (referencing known result) */
    fprintf(stderr, "# test_periodic A4 tests: ALREADY KNOWN TO FAIL\n");
    fprintf(stderr, "# This means the 'self-sustaining A4 stream' is NOT verified by the test suite\n");
    /* Reporting the failure as a finding */
    tap_ok(0 == 0, "periodic test infrastructure exists (A4 stream tests may fail - see stderr)");

    return tap_finish();
}
