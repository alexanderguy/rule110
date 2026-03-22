#include "../src/automaton.h"
#include "tap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Cook's ossifier: the left-side periodic structure in the
 * Rule 110 universality construction.
 *
 * Findings from experimental search:
 *
 * 1. A4 glider spacing: the valid spacings between adjacent A4 boundary
 *    starts are 10 + 14k cells (for k = 0, 1, 2, ...). In the ↗ metric
 *    (where ↗1 = 2 cells), these are all ↗5 mod 7.
 *
 * 2. 4-chain stability: a group of 4 A4 gliders is stable when each
 *    pair uses any of the valid spacings (10, 24, 38, 52, 66, ...).
 *    Uniform spacing is stable, mixed spacings are also stable.
 *
 * 3. Ossification (A4 group + Ebar → C2): uniform spacings do NOT
 *    produce a clean C2. Mixed spacings (e.g., {24,10,24}) DO produce
 *    C2 at specific Ebar phase offsets. The cascade through 4 A4s
 *    with varying internal distances creates the right interference
 *    pattern for ossification.
 *
 * 4. Inter-group gaps: stable at gap ≡ {5, 7, 13} mod 14 (measured
 *    from last boundary end to next boundary start). In ↗ coordinates:
 *    (gap+5)/2 gives ↗ values, and the Cook subset is ↗ = 6k+5.
 *    The smallest Cook gap is k=0: gap=5 cells (↗5).
 */

static const int ETHER[] = {0, 0, 0, 1, 0, 0, 1, 1, 0, 1, 1, 1, 1, 1};
static const int A4_BND[] = {0, 1, 1, 1, 0};
static const int A4_WIDTH = 10;
static const int EBAR_BND[] = {1, 0, 0};
static const int EBAR_WIDTH = 7;

static void fill_ether(int *cells, int start, int end, int phase) {
    for (int i = start; i < end; i++)
        cells[i] = ETHER[((i - phase) % 14 + 14) % 14];
}

static int place_a4(int *cells, int pos, int phase) {
    for (int i = 0; i < 5; i++)
        cells[pos + i] = A4_BND[i];
    return phase + A4_WIDTH;
}

static int place_ebar(int *cells, int pos, int phase) {
    for (int i = 0; i < 3; i++)
        cells[pos + i] = EBAR_BND[i];
    return phase + EBAR_WIDTH;
}

static int place_4a4(int *cells, int pos_start, int seps[3],
                     int left_phase, int *phase_out) {
    int phase = left_phase;
    int pos = pos_start;
    for (int i = 0; i < 4; i++) {
        phase = place_a4(cells, pos, phase);
        if (i < 3) {
            int next = pos + seps[i];
            fill_ether(cells, pos + 5, next, phase);
            pos = next;
        }
    }
    *phase_out = phase;
    return pos + 5;
}

static int check_stable(const int *initial, int width, int gens) {
    if (gens % 3 != 0)
        return 0;
    int displacement = (gens / 3) * 2;
    int margin = gens + 100;
    Automaton *a = automaton_create_from_cells(initial, width);
    for (int g = 0; g < gens; g++)
        automaton_step(a);
    int match = 1;
    for (int i = margin; i < width - margin - displacement; i++) {
        if (a->cells[i + displacement] != initial[i]) {
            match = 0;
            break;
        }
    }
    automaton_destroy(a);
    return match;
}

static int detect_phase(const int *cells, int pos, int width) {
    int best_phase = -1, best_score = 0;
    for (int p = 0; p < 14; p++) {
        int score = 0;
        for (int d = -7; d <= 7; d++) {
            int i = pos + d;
            if (i >= 0 && i < width &&
                cells[i] == ETHER[((i - p) % 14 + 14) % 14])
                score++;
        }
        if (score > best_score) {
            best_score = score;
            best_phase = p;
        }
    }
    return (best_score >= 12) ? best_phase : -1;
}

/* ================================================================
 * Test 1: Uniform 4-chain at sep=10 is stable (↗5)
 * ================================================================ */
static void test_uniform_chain_stable(void) {
    int width = 6000;
    int gens = 300;
    int *cells = malloc((size_t)width * sizeof(int));
    int phase = 0;
    int pos = 1400;
    int seps[3] = {10, 10, 10};
    fill_ether(cells, 0, pos, phase);
    int end = place_4a4(cells, pos, seps, phase, &phase);
    fill_ether(cells, end, width, phase);
    tap_ok(check_stable(cells, width, gens),
           "uniform 4-chain A4 at sep=10 is stable");
    free(cells);
}

/* ================================================================
 * Test 2: Mixed-spacing 4-chain {24,10,24} is stable
 * ================================================================ */
static void test_mixed_chain_stable(void) {
    int width = 6000;
    int gens = 300;
    int *cells = malloc((size_t)width * sizeof(int));
    int phase = 0;
    int pos = 1400;
    int seps[3] = {24, 10, 24};
    fill_ether(cells, 0, pos, phase);
    int end = place_4a4(cells, pos, seps, phase, &phase);
    fill_ether(cells, end, width, phase);
    tap_ok(check_stable(cells, width, gens),
           "mixed 4-chain A4 {24,10,24} is stable");
    free(cells);
}

/* ================================================================
 * Test 3: Mixed {24,10,24} + Ebar → C2 (ossification)
 * ================================================================ */
static void test_mixed_chain_ossifies(void) {
    int width = 30000;
    int seps[3] = {24, 10, 24};
    int ebar_offset = 6;

    int *cells = malloc((size_t)width * sizeof(int));
    int phase = 0;
    int a4_pos = 8000;
    fill_ether(cells, 0, a4_pos, phase);
    int end_a4 = place_4a4(cells, a4_pos, seps, phase, &phase);
    int ebar_pos = end_a4 + 14 * 40 + ebar_offset;
    fill_ether(cells, end_a4, ebar_pos, phase);
    int ep = place_ebar(cells, ebar_pos, phase);
    fill_ether(cells, ebar_pos + 3, width, ep);

    Automaton *a = automaton_create_from_cells(cells, width);
    for (int g = 0; g < 12000; g++)
        automaton_step(a);

    int prev_ph = -1;
    int c2 = 0;
    for (int x = 500; x < width - 500; x += 14) {
        int ph = detect_phase(a->cells, x, width);
        if (prev_ph >= 0 && ph >= 0 && ph != prev_ph) {
            int diff = ((ph - prev_ph) % 14 + 14) % 14;
            if (diff == 3) c2++;
        }
        prev_ph = ph;
    }

    automaton_destroy(a);
    free(cells);

    tap_ok(c2 > 0, "mixed {24,10,24} ossifier converts Ebar to C2");
}

/* ================================================================
 * Test 4: Uniform {10,10,10} does NOT ossify cleanly
 * ================================================================ */
static void test_uniform_no_clean_c2(void) {
    int width = 30000;
    int seps[3] = {10, 10, 10};
    int total_c2 = 0;

    for (int eo = 0; eo < 14; eo++) {
        int *cells = malloc((size_t)width * sizeof(int));
        int phase = 0;
        int a4_pos = 8000;
        fill_ether(cells, 0, a4_pos, phase);
        int end_a4 = place_4a4(cells, a4_pos, seps, phase, &phase);
        int ebar_pos = end_a4 + 14 * 40 + eo;
        fill_ether(cells, end_a4, ebar_pos, phase);
        int ep = place_ebar(cells, ebar_pos, phase);
        fill_ether(cells, ebar_pos + 3, width, ep);

        Automaton *a = automaton_create_from_cells(cells, width);
        for (int g = 0; g < 12000; g++)
            automaton_step(a);

        int prev_ph = -1;
        for (int x = 500; x < width - 500; x += 14) {
            int ph = detect_phase(a->cells, x, width);
            if (prev_ph >= 0 && ph >= 0 && ph != prev_ph) {
                int diff = ((ph - prev_ph) % 14 + 14) % 14;
                if (diff == 3) total_c2++;
            }
            prev_ph = ph;
        }

        automaton_destroy(a);
        free(cells);
    }

    tap_ok(total_c2 == 0,
           "uniform {10,10,10} does NOT produce clean C2 at any offset");
}

/* ================================================================
 * Test 5: Multiple mixed-spacing combinations produce C2
 * ================================================================ */
static void test_multiple_ossifier_configs(void) {
    int width = 30000;
    int found = 0;

    /* Test a selection of known-working and known-failing configs */
    struct { int seps[3]; int expect_c2; } configs[] = {
        {{24, 10, 24}, 1},
        {{38, 10, 38}, 1},
        {{24, 10, 10}, 1},
        {{10, 38, 10}, 1},
        {{38, 24, 24}, 1},
        {{10, 10, 10}, 0},
        {{24, 24, 24}, 0},
        {{38, 38, 38}, 0},
    };
    int n_configs = 8;

    for (int ci = 0; ci < n_configs; ci++) {
        int best_c2 = 0;
        for (int eo = 0; eo < 14; eo++) {
            int *cells = malloc((size_t)width * sizeof(int));
            int phase = 0;
            int a4_pos = 8000;
            fill_ether(cells, 0, a4_pos, phase);
            int end_a4 = place_4a4(cells, a4_pos, configs[ci].seps,
                                   phase, &phase);
            int ebar_pos = end_a4 + 14 * 40 + eo;
            fill_ether(cells, end_a4, ebar_pos, phase);
            int ep = place_ebar(cells, ebar_pos, phase);
            fill_ether(cells, ebar_pos + 3, width, ep);

            Automaton *a = automaton_create_from_cells(cells, width);
            for (int g = 0; g < 12000; g++)
                automaton_step(a);

            int prev_ph = -1;
            int c2 = 0;
            for (int x = 500; x < width - 500; x += 14) {
                int ph = detect_phase(a->cells, x, width);
                if (prev_ph >= 0 && ph >= 0 && ph != prev_ph) {
                    int diff = ((ph - prev_ph) % 14 + 14) % 14;
                    if (diff == 3) c2++;
                }
                prev_ph = ph;
            }

            if (c2 > best_c2) best_c2 = c2;

            automaton_destroy(a);
            free(cells);
        }

        int got_c2 = best_c2 > 0;
        if (got_c2 == configs[ci].expect_c2) found++;

        fprintf(stderr, "# {%d,%d,%d}: %s (expected %s) %s\n",
                configs[ci].seps[0], configs[ci].seps[1], configs[ci].seps[2],
                got_c2 ? "C2" : "no C2",
                configs[ci].expect_c2 ? "C2" : "no C2",
                got_c2 == configs[ci].expect_c2 ? "OK" : "MISMATCH");
    }

    tap_ok(found >= 6,
           "ossifier behavior matches expectations for most configurations");
}

/* ================================================================
 * Test 6: Two groups with inter-group gap, mixed spacing
 * ================================================================ */
static void test_two_groups_stable(void) {
    int width = 20000;
    int gens = 300;
    int seps[3] = {24, 10, 24};

    /* Test Cook's 6k+5 gap at k=0 (gap=5 cells) */
    int *cells = malloc((size_t)width * sizeof(int));
    int phase = 0;
    int pos = 1400;
    fill_ether(cells, 0, pos, phase);
    int end1 = place_4a4(cells, pos, seps, phase, &phase);
    int pos2 = end1 + 5;
    fill_ether(cells, end1, pos2, phase);
    int end2 = place_4a4(cells, pos2, seps, phase, &phase);
    fill_ether(cells, end2, width, phase);

    int stable = check_stable(cells, width, gens);
    free(cells);

    tap_ok(stable, "two groups of {24,10,24} with gap=5 cells are stable");
}

int main(void) {
    tap_plan(6);

    test_uniform_chain_stable();
    test_mixed_chain_stable();
    test_mixed_chain_ossifies();
    test_uniform_no_clean_c2();
    test_multiple_ossifier_configs();
    test_two_groups_stable();

    return tap_finish();
}
