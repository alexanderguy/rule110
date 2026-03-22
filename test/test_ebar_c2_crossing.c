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

/*
 * Test if Ebar cleanly crosses a C2 at a given gap.
 *
 * Setup: ether(phase 0) | C2 boundary | ether(phase 3) | Ebar | ether(phase 10)
 *
 * The "gap" is the number of cells between the C2 boundary cell and the
 * first Ebar boundary cell. That is, the C2 is at position c2_pos, and
 * the Ebar boundary starts at c2_pos + 1 + gap.
 *
 * After enough generations for the Ebar to travel past the C2, we check:
 * 1. The C2 still exists (a phase transition of 3 is detectable)
 * 2. The Ebar still exists (a leftward-moving structure persists)
 *
 * Returns: 1 if clean crossing, 0 otherwise.
 */
static int test_crossing(int gap) {
    int width = 3000;
    int c2_pos = 400;

    /* C2 at left_phase 0: pos_offset=0, boundary=1 */
    /* Align c2_pos to pos%14 == 0 */
    c2_pos = (c2_pos / 14) * 14;

    int ebar_start = c2_pos + 1 + gap;

    /* Ebar boundary: {1, 0, 0}, width 7 */
    int ebar_end = ebar_start + 3;

    if (ebar_end + 200 >= width)
        return -1;

    int *cells = malloc((size_t)width * sizeof(int));

    /* Left ether at phase 0 */
    fill_ether(cells, 0, c2_pos, 0);

    /* C2 boundary */
    cells[c2_pos] = 1;

    /* Ether between C2 and Ebar at phase 3 (C2 shifts phase by 3) */
    fill_ether(cells, c2_pos + 1, ebar_start, 3);

    /* Ebar boundary */
    cells[ebar_start] = 1;
    cells[ebar_start + 1] = 0;
    cells[ebar_start + 2] = 0;

    /* Right ether at phase 3+7=10 (Ebar has width 7) */
    fill_ether(cells, ebar_end, width, 10);

    Automaton *a = automaton_create_from_cells(cells, width);

    /* Run enough generations for Ebar to cross the C2.
     * Ebar moves left at 8 cells per 30 generations.
     * It needs to travel 'gap' cells, so we need roughly gap * 30/8 gens.
     * Add extra settling time. */
    int gens = (gap * 30 / 8) + 500;
    if (gens < 1500) gens = 1500;

    for (int g = 0; g < gens; g++)
        automaton_step(a);

    /* Check for C2 survival: scan for phase transitions in the central region.
     * After crossing, the C2 should still be stationary, and there should be
     * a phase-3 transition somewhere. */
    int found_c2 = 0;
    int margin = 100;

    /* Scan well to the left of original C2 position (Ebar has passed through) */
    int scan_start = margin;
    int scan_end = width - margin;

    int prev_phase = -1;
    int prev_pos = -1;
    (void)prev_pos;
    for (int i = scan_start; i < scan_end; i += 7) {
        int ph = detect_phase(a->cells, i, width);
        if (prev_phase >= 0 && ph >= 0 && ph != prev_phase) {
            int diff = ((ph - prev_phase) % 14 + 14) % 14;
            if (diff == 3) {
                found_c2 = 1;
                break;
            }
        }
        if (ph >= 0) {
            prev_phase = ph;
            prev_pos = i;
        }
    }

    /* Also check if we still see two distinct phase regions (not total chaos) */
    int phase_at_left = detect_phase(a->cells, margin + 50, width);
    int phase_at_right = detect_phase(a->cells, width - margin - 50, width);
    int has_structure = (phase_at_left >= 0 && phase_at_right >= 0);

    automaton_destroy(a);
    free(cells);

    return found_c2 && has_structure;
}

int main(void) {
    fprintf(stderr, "# Ebar-C2 crossing scan: gap = cells between C2 and Ebar\n");
    fprintf(stderr, "# C2 at phase 0 (boundary 1), Ebar boundary {1,0,0}\n");
    fprintf(stderr, "#\n");

    int clean_gaps[256];
    int num_clean = 0;

    /* Scan gaps from 20 to 250 */
    for (int gap = 20; gap <= 250; gap++) {
        int result = test_crossing(gap);
        if (result < 0)
            continue;
        if (result) {
            clean_gaps[num_clean++] = gap;
            fprintf(stderr, "# gap=%3d: CLEAN CROSSING\n", gap);
        }
    }

    fprintf(stderr, "#\n# Summary: %d clean crossings out of range [20..250]\n", num_clean);

    /* Analyze the pattern */
    if (num_clean >= 2) {
        fprintf(stderr, "# Clean gaps:");
        for (int i = 0; i < num_clean; i++)
            fprintf(stderr, " %d", clean_gaps[i]);
        fprintf(stderr, "\n");

        fprintf(stderr, "# Differences between consecutive clean gaps:");
        for (int i = 1; i < num_clean; i++)
            fprintf(stderr, " %d", clean_gaps[i] - clean_gaps[i - 1]);
        fprintf(stderr, "\n");

        fprintf(stderr, "# gap mod 14:");
        for (int i = 0; i < num_clean; i++)
            fprintf(stderr, " %d", clean_gaps[i] % 14);
        fprintf(stderr, "\n");

        fprintf(stderr, "# gap mod 7:");
        for (int i = 0; i < num_clean; i++)
            fprintf(stderr, " %d", clean_gaps[i] % 7);
        fprintf(stderr, "\n");

        fprintf(stderr, "# gap mod 4:");
        for (int i = 0; i < num_clean; i++)
            fprintf(stderr, " %d", clean_gaps[i] % 4);
        fprintf(stderr, "\n");

        fprintf(stderr, "# gap mod 2:");
        for (int i = 0; i < num_clean; i++)
            fprintf(stderr, " %d", clean_gaps[i] % 2);
        fprintf(stderr, "\n");
    }

    tap_plan(1);
    tap_ok(num_clean >= 5, "found at least 5 clean Ebar-C2 crossing gaps");

    return tap_finish();
}
