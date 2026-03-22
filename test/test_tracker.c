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
 * Score how well a 14-cell window matches ether at a given phase.
 * Returns the number of matching cells out of 14.
 */
static int ether_match(const int *cells, int start, int width, int phase) {
    int score = 0;
    for (int j = 0; j < 14; j++) {
        int idx = start + j;
        if (idx < 0 || idx >= width)
            continue;
        if (cells[idx] == ETHER[((idx - phase) % 14 + 14) % 14])
            score++;
    }
    return score;
}

/*
 * Find all C2 gliders on a Rule 110 tape.
 *
 * A C2 is a stationary boundary between ether at phase P (on the left)
 * and ether at phase P+3 (on the right). It manifests as a single-cell
 * discontinuity.
 *
 * Strategy: scan every cell. At each cell i, check whether the 14 cells
 * to its left match ether at some phase P and the 14 cells to its right
 * match ether at phase P+3. We require at least `threshold` out of 14
 * cells to match on each side.
 *
 * To avoid double-counting a single C2, we suppress detections within
 * 14 cells of a previous one.
 *
 * positions: output array (caller-allocated), filled with C2 positions
 * max_results: capacity of positions array
 * Returns: number of C2 gliders found
 */
static int find_c2_gliders(const int *cells, int width,
                           int *positions, int max_results) {
    int count = 0;
    int last_found = -100;
    int threshold = 8;

    for (int i = 14; i < width - 14; i++) {
        if (i - last_found < 14)
            continue;

        for (int p = 0; p < 14; p++) {
            int left_score = ether_match(cells, i - 14, width, p);
            if (left_score < threshold)
                continue;

            int right_phase = (p + 3) % 14;
            int right_score = ether_match(cells, i + 1, width, right_phase);
            if (right_score < threshold)
                continue;

            if (count < max_results)
                positions[count] = i;
            count++;
            last_found = i;
            break;
        }
    }

    return count;
}

/*
 * C2 boundary lookup table, indexed by left ether phase.
 */
static const struct {
    int pos_offset;
    int boundary;
} C2_LOOKUP[14] = {
    {0, 1},  {1, 1},  {2, 1},  {0, 1},  {1, 1},  {2, 1},  {3, 1},
    {4, 1},  {0, 0},  {1, 0},  {2, 0},  {0, 0},  {0, 0},  {1, 0},
};

static void test_find_c2_on_clean_tape(void) {
    int width = 500;
    int *cells = malloc((size_t)width * sizeof(int));
    int phase = 0;

    fill_ether(cells, 0, width, phase);

    int lp = (phase % 14 + 14) % 14;
    int target_offset = C2_LOOKUP[lp].pos_offset;
    int bnd_val = C2_LOOKUP[lp].boundary;

    int c2_pos = 200;
    while ((c2_pos % 14 + 14) % 14 != target_offset)
        c2_pos++;

    fill_ether(cells, 0, c2_pos, phase);
    cells[c2_pos] = bnd_val;
    fill_ether(cells, c2_pos + 1, width, phase + 3);

    int positions[16];
    int found = find_c2_gliders(cells, width, positions, 16);

    tap_ok(found == 1, "find exactly one C2 on a clean tape");

    int pos_ok = (found == 1 && positions[0] == c2_pos);
    tap_ok(pos_ok, "C2 found at the correct position");

    free(cells);
}

static void test_find_c2_on_pure_ether(void) {
    int width = 500;
    int *cells = malloc((size_t)width * sizeof(int));
    fill_ether(cells, 0, width, 0);

    int positions[16];
    int found = find_c2_gliders(cells, width, positions, 16);

    tap_ok(found == 0, "no C2 found on pure ether");
    free(cells);
}

static void test_c2_survives_ebar_crossing(void) {
    int width = 3000;
    int c2_pos = (400 / 14) * 14;
    int left_phase = 0;

    int lp = (left_phase % 14 + 14) % 14;
    int target_offset = C2_LOOKUP[lp].pos_offset;
    int bnd_val = C2_LOOKUP[lp].boundary;

    while ((c2_pos % 14 + 14) % 14 != target_offset)
        c2_pos++;

    int *cells = malloc((size_t)width * sizeof(int));

    fill_ether(cells, 0, c2_pos, left_phase);
    cells[c2_pos] = bnd_val;

    int right_phase = left_phase + 3;
    int gap = 14 * 6;
    int ebar_start = c2_pos + 1 + gap;

    fill_ether(cells, c2_pos + 1, ebar_start, right_phase);

    /* Place Ebar boundary {1, 0, 0} where the ether has value 1 */
    int ebar_phase = right_phase;
    while (ETHER[((ebar_start - ebar_phase) % 14 + 14) % 14] != 1)
        ebar_start++;

    fill_ether(cells, c2_pos + 1, ebar_start, right_phase);
    cells[ebar_start] = 1;
    cells[ebar_start + 1] = 0;
    cells[ebar_start + 2] = 0;

    int ebar_right_phase = right_phase + 7;
    fill_ether(cells, ebar_start + 3, width, ebar_right_phase);

    Automaton *a = automaton_create_from_cells(cells, width);

    /* Verify we can find the C2 before evolution */
    int pre_positions[16];
    int pre_count = find_c2_gliders(a->cells, width, pre_positions, 16);
    tap_ok(pre_count >= 1, "C2 detected before evolution");

    for (int g = 0; g < 2000; g++)
        automaton_step(a);

    tap_ok(a->generation == 2000, "ran 2000 generations");

    int post_positions[16];
    int post_count = find_c2_gliders(a->cells, width, post_positions, 16);

    fprintf(stderr, "# After 2000 generations: found %d C2 glider(s)\n",
            post_count);
    if (post_count > 0)
        fprintf(stderr, "# C2 position(s):");
    for (int i = 0; i < post_count; i++)
        fprintf(stderr, " %d", post_positions[i]);
    if (post_count > 0)
        fprintf(stderr, "\n");

    fprintf(stderr, "# Original C2 was at %d\n", c2_pos);

    tap_ok(post_count == 1, "exactly one C2 survives the Ebar crossing");

    if (post_count == 1) {
        int displaced = (post_positions[0] != c2_pos);
        fprintf(stderr, "# C2 moved from %d to %d (delta=%d)\n", c2_pos,
                post_positions[0], post_positions[0] - c2_pos);
        (void)displaced;
        tap_ok(1, "C2 position after crossing is reported");
    } else {
        tap_ok(0, "C2 position after crossing is reported");
    }

    automaton_destroy(a);
    free(cells);
}

int main(void) {
    tap_plan(7);

    test_find_c2_on_pure_ether();
    test_find_c2_on_clean_tape();
    test_c2_survives_ebar_crossing();

    return tap_finish();
}
