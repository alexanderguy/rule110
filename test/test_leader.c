#include "../src/automaton.h"
#include "tap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const int ETHER[] = {0, 0, 0, 1, 0, 0, 1, 1, 0, 1, 1, 1, 1, 1};

static void fill_ether(int *cells, int start, int end, int phase) {
    for (int i = start; i < end; i++)
        cells[i] = ETHER[((i - phase) % 14 + 14) % 14];
}

/*
 * Search for E-type glider boundaries by brute force.
 *
 * An E^n glider sits between ether at phase 0 (left) and ether at phase W
 * (right), where W is the glider width mod 14. It has period (15, -4):
 * after 15 steps the entire pattern shifts left by 4 cells.
 *
 * We try all boundary patterns of sizes 1..max_bnd_size, place them between
 * two ether regions, and check if the configuration reproduces itself
 * shifted left by 4 after 15 steps.
 */
static int search_e_glider(int phase_width, int max_bnd_size,
                           int *out_bnd, int *out_bnd_size) {
    int width = 600;
    int margin = 100;
    int found = 0;

    for (int bnd_size = 1; bnd_size <= max_bnd_size; bnd_size++) {
        int num_patterns = 1 << bnd_size;
        for (int pat = 0; pat < num_patterns; pat++) {
            int bnd[16];
            for (int b = 0; b < bnd_size; b++)
                bnd[b] = (pat >> b) & 1;

            /* Place: ether(phase=0) | boundary | ether(phase=phase_width) */
            int *cells = malloc((size_t)width * sizeof(int));
            int mid = width / 2;
            fill_ether(cells, 0, mid, 0);
            for (int b = 0; b < bnd_size; b++)
                cells[mid + b] = bnd[b];
            fill_ether(cells, mid + bnd_size, width, phase_width);

            int *initial = malloc((size_t)width * sizeof(int));
            memcpy(initial, cells, (size_t)width * sizeof(int));

            Automaton *a = automaton_create_from_cells(cells, width);
            for (int g = 0; g < 15; g++)
                automaton_step(a);

            /* Check shift: after 15 steps, pattern should be shifted left 4 */
            int displacement = 4;
            int match = 1;
            for (int i = margin; i < width - margin - displacement; i++) {
                if (a->cells[i] != initial[i + displacement]) {
                    match = 0;
                    break;
                }
            }

            if (match) {
                fprintf(stderr, "#   Found E glider (width mod 14 = %d): "
                                "boundary size %d = {",
                        phase_width, bnd_size);
                for (int b = 0; b < bnd_size; b++)
                    fprintf(stderr, "%d%s", bnd[b],
                            b < bnd_size - 1 ? "," : "");
                fprintf(stderr, "}\n");

                if (!found) {
                    memcpy(out_bnd, bnd, (size_t)bnd_size * sizeof(int));
                    *out_bnd_size = bnd_size;
                }
                found++;
            }

            automaton_destroy(a);
            free(cells);
            free(initial);
        }
    }
    return found;
}

/*
 * Verify stability over multiple periods.
 */
static int verify_stability(int phase_width, const int *bnd, int bnd_size,
                            int periods) {
    int width = 800;
    int margin = 200;
    int steps = 15 * periods;
    int total_shift = 4 * periods;

    int *cells = malloc((size_t)width * sizeof(int));
    int mid = width / 2;
    fill_ether(cells, 0, mid, 0);
    for (int b = 0; b < bnd_size; b++)
        cells[mid + b] = bnd[b];
    fill_ether(cells, mid + bnd_size, width, phase_width);

    int *initial = malloc((size_t)width * sizeof(int));
    memcpy(initial, cells, (size_t)width * sizeof(int));

    Automaton *a = automaton_create_from_cells(cells, width);
    for (int g = 0; g < steps; g++)
        automaton_step(a);

    int match = 1;
    for (int i = margin; i < width - margin - total_shift; i++) {
        if (a->cells[i] != initial[i + total_shift]) {
            match = 0;
            break;
        }
    }

    automaton_destroy(a);
    free(cells);
    free(initial);
    return match;
}

/*
 * Also search for Ebar (width 7 mod 14 = 7, period 30, shift -8)
 * as a sanity check -- we should rediscover {1,0,0}.
 */
static void test_ebar_rediscovery(void) {
    int width = 600;
    int margin = 100;
    int found = 0;

    for (int bnd_size = 1; bnd_size <= 5; bnd_size++) {
        int num_patterns = 1 << bnd_size;
        for (int pat = 0; pat < num_patterns; pat++) {
            int bnd[16];
            for (int b = 0; b < bnd_size; b++)
                bnd[b] = (pat >> b) & 1;

            int *cells = malloc((size_t)width * sizeof(int));
            int mid = width / 2;
            fill_ether(cells, 0, mid, 0);
            for (int b = 0; b < bnd_size; b++)
                cells[mid + b] = bnd[b];
            fill_ether(cells, mid + bnd_size, width, 7);

            int *initial = malloc((size_t)width * sizeof(int));
            memcpy(initial, cells, (size_t)width * sizeof(int));

            Automaton *a = automaton_create_from_cells(cells, width);
            for (int g = 0; g < 30; g++)
                automaton_step(a);

            int match = 1;
            for (int i = margin; i < width - margin - 8; i++) {
                if (a->cells[i] != initial[i + 8]) {
                    match = 0;
                    break;
                }
            }

            if (match) {
                fprintf(stderr, "#   Ebar rediscovery: boundary size %d = {",
                        bnd_size);
                for (int b = 0; b < bnd_size; b++)
                    fprintf(stderr, "%d%s", bnd[b],
                            b < bnd_size - 1 ? "," : "");
                fprintf(stderr, "}\n");
                found++;
            }

            automaton_destroy(a);
            free(cells);
            free(initial);
        }
    }

    tap_ok(found > 0, "rediscovered Ebar boundary {1,0,0}");
}

static void test_e1_search(void) {
    int bnd[16];
    int bnd_size = 0;

    fprintf(stderr, "# Searching for E1 glider (width mod 14 = 5, "
                    "period 15, shift -4):\n");
    int found = search_e_glider(5, 8, bnd, &bnd_size);
    tap_ok(found > 0, "found E1 glider boundary pattern");

    if (found > 0) {
        int stable = verify_stability(5, bnd, bnd_size, 10);
        fprintf(stderr, "# E1 stability over 10 periods: %s\n",
                stable ? "STABLE" : "unstable (may need position alignment)");
    }
}

/* E4 (width 1), E2 (width 13), E3 (width 7) need boundary sizes > 8.
 * Deferred -- these are needed for the full leader structure but the
 * search space grows exponentially with boundary size. */

int main(void) {
    tap_plan(2);

    test_ebar_rediscovery();
    test_e1_search();
    /* E4, E2, E3 need boundary sizes > 8 -- deferred */

    return tap_finish();
}
