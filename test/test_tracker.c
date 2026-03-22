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
 * Detect the best-matching ether phase for a window of cells.
 * Returns the phase (0-13) or -1 if no good match.
 */
static int detect_phase(const int *cells, int center, int width, int radius) {
    int best_phase = -1, best_score = 0;
    for (int p = 0; p < 14; p++) {
        int score = 0;
        for (int d = -radius; d <= radius; d++) {
            int i = center + d;
            if (i >= 0 && i < width && cells[i] == ETHER[((i - p) % 14 + 14) % 14])
                score++;
        }
        if (score > best_score) {
            best_score = score;
            best_phase = p;
        }
    }
    int total = 2 * radius + 1;
    return (best_score >= total - 4) ? best_phase : -1;
}

/*
 * Find C2 gliders by detecting phase-3 transitions.
 * Scans every 7 cells, looking for the ether phase to jump by +3.
 * Uses separate left and right windows to detect the transition.
 */
static int find_c2_gliders(const int *cells, int width, int start, int end,
                            int *positions, int max_results) {
    int count = 0;
    int last_found = -100;

    for (int i = start + 14; i < end - 14; i++) {
        if (i - last_found < 28)
            continue;

        /* Check left window (i-21..i-8) and right window (i+8..i+21) */
        int left_phase = detect_phase(cells, i - 14, width, 7);
        int right_phase = detect_phase(cells, i + 14, width, 7);

        if (left_phase < 0 || right_phase < 0)
            continue;

        int diff = ((right_phase - left_phase) % 14 + 14) % 14;
        if (diff == 3) {
            if (count < max_results)
                positions[count] = i;
            count++;
            last_found = i;
        }
    }

    return count;
}

static const struct {
    int pos_offset;
    int boundary;
} C2_LOOKUP[14] = {
    {0, 1}, {1, 1}, {2, 1}, {0, 1}, {1, 1}, {2, 1}, {3, 1},
    {4, 1}, {0, 0}, {1, 0}, {2, 0}, {0, 0}, {0, 0}, {1, 0},
};

static int place_c2_aligned(int *cells, int *cursor, int *phase, int width) {
    int lp = ((*phase) % 14 + 14) % 14;
    int tgt = C2_LOOKUP[lp].pos_offset;
    int bv = C2_LOOKUP[lp].boundary;
    while ((*cursor % 14 + 14) % 14 != tgt) {
        if (*cursor < width)
            cells[*cursor] = ETHER[((*cursor - *phase) % 14 + 14) % 14];
        (*cursor)++;
    }
    int pos = *cursor;
    if (pos < width)
        cells[pos] = bv;
    *phase += 3;
    (*cursor)++;
    return pos;
}

int main(void) {
    tap_plan(4);

    int width = 8000;
    int margin = 3000;
    int *cells = malloc((size_t)width * sizeof(int));
    int positions[64];

    /* Test 1: pure ether should have 0 C2s */
    fill_ether(cells, 0, width, 0);
    int n = find_c2_gliders(cells, width, margin, width - margin, positions, 64);
    tap_ok(n == 0, "no C2 on pure ether");

    /* Test 2: one C2 at phase 0 */
    int phase = 0, cursor = margin;
    fill_ether(cells, 0, cursor, phase);
    int c2_pos = place_c2_aligned(cells, &cursor, &phase, width);
    fill_ether(cells, cursor, width, phase);

    n = find_c2_gliders(cells, width, margin - 100, width - margin + 100, positions, 64);
    fprintf(stderr, "# Test 2: found %d C2(s), c2_pos=%d, scan=[%d,%d]\n",
            n, c2_pos, margin - 100, width - margin + 100);
    if (n > 0) fprintf(stderr, "# First found at position %d\n", positions[0]);
    tap_ok(n == 1, "find exactly one C2 on clean tape");

    /* Test 3: C2 + Ebar crossing -- C2 should survive */
    phase = 0;
    cursor = margin;
    fill_ether(cells, 0, cursor, phase);
    c2_pos = place_c2_aligned(cells, &cursor, &phase, width);
    /* Use gap=86 (known crossing gap for phase 0->3) */
    fill_ether(cells, cursor, cursor + 86, phase);
    cursor += 86;
    /* Place Ebar */
    while (ETHER[((cursor - phase) % 14 + 14) % 14] != 1) {
        cells[cursor] = ETHER[((cursor - phase) % 14 + 14) % 14];
        cursor++;
    }
    cells[cursor] = 1;
    cells[cursor + 1] = 0;
    cells[cursor + 2] = 0;
    phase += 7;
    cursor += 3;
    fill_ether(cells, cursor, width, phase);

    Automaton *a = automaton_create_from_cells(cells, width);
    for (int g = 0; g < 2000; g++)
        automaton_step(a);

    /* Use phase-profile scan: walk through cells, find phase-3 jumps */
    int new_c2_pos = -1;
    {
        int prev_ph = -1;
        for (int i = 2500; i < width - 2500; i += 2) {
            int ph = detect_phase(a->cells, i, width, 7);
            if (prev_ph >= 0 && ph >= 0 && ph != prev_ph) {
                int diff = ((ph - prev_ph) % 14 + 14) % 14;
                if (diff == 3) {
                    new_c2_pos = i;
                    fprintf(stderr, "# Phase jump %d->%d at pos %d\n",
                            prev_ph, ph, i);
                    break;
                } else if (diff != 0) {
                    fprintf(stderr, "# Phase change %d->%d at pos %d (diff=%d)\n",
                            prev_ph, ph, i, diff);
                }
            }
            prev_ph = ph;
        }
    }
    fprintf(stderr, "# Original C2 at %d, found after crossing at %d\n",
            c2_pos, new_c2_pos);
    if (new_c2_pos >= 0)
        fprintf(stderr, "# Displacement: %+d cells\n", new_c2_pos - c2_pos);

    tap_ok(new_c2_pos >= 0, "C2 survives Ebar crossing (phase-profile scan)");

    /* Test 4: displacement is bounded and leftward (Ebar pushes C2 left) */
    if (new_c2_pos >= 0) {
        int disp = new_c2_pos - c2_pos;
        tap_ok(disp < 0 && disp > -300, "C2 displaced leftward by < 300 cells");
    } else {
        tap_ok(0, "C2 displacement check (no C2 found)");
    }

    automaton_destroy(a);
    free(cells);

    return tap_finish();
}
