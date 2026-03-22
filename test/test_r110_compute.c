#include "../src/automaton.h"
#include "tap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Test that Rule 110 autonomously performs the CTS "append" operation.
 *
 * Layout (left to right):
 *   [margin] [5 ossifier groups] [gap] [C2 tape] [crossing gap] [Ebar] [margin]
 *
 * The Ebar travels left, crosses the C2 (displacing it by -132 cells),
 * continues left, and hits the ossifier chain which converts it into a
 * new C2. If we end up with 2 C2 gliders where we started with 1, the
 * "append 1 to [1]" operation was performed entirely by Rule 110.
 */

static const int ETHER[] = {0, 0, 0, 1, 0, 0, 1, 1, 0, 1, 1, 1, 1, 1};
static const int A4_BND[] = {0, 1, 1, 1, 0};

static void fill_ether(int *cells, int start, int end, int phase) {
    for (int i = start; i < end; i++)
        cells[i] = ETHER[((i - phase) % 14 + 14) % 14];
}

static int detect_phase(const int *cells, int pos, int width) {
    int bp = -1, bs = 0;
    for (int p = 0; p < 14; p++) {
        int s = 0;
        for (int d = -7; d <= 7; d++) {
            int i = pos + d;
            if (i >= 0 && i < width &&
                cells[i] == ETHER[((i - p) % 14 + 14) % 14])
                s++;
        }
        if (s > bs) { bs = s; bp = p; }
    }
    return (bs >= 11) ? bp : -1;
}

/*
 * Place a group of 4 A4 gliders with mixed spacing {24,10,24}.
 * Aligns each A4 boundary to an ether-compatible position.
 * Returns the cursor position after the last A4 boundary.
 */
static int place_a4_group(int *cells, int pos, int *phase, int width) {
    int seps[] = {24, 10, 24};
    int cursor = pos;
    for (int i = 0; i < 4; i++) {
        /* Align to a valid A4 position within the ether period */
        while (cursor % 14 != 0 && cursor % 14 != 6 && cursor % 14 != 12) {
            cells[cursor] = ETHER[((cursor - *phase) % 14 + 14) % 14];
            cursor++;
        }
        for (int j = 0; j < 5; j++) {
            if (cursor + j < width)
                cells[cursor + j] = A4_BND[j];
        }
        *phase += 10;
        cursor += 5;
        if (i < 3) {
            fill_ether(cells, cursor, cursor + seps[i], *phase);
            cursor += seps[i];
        }
    }
    return cursor;
}

/*
 * Place a C2 glider at the next valid position given the current phase.
 * Returns the position of the boundary cell.
 */
static const struct { int p; int b; } C2L[14] = {
    {0,1},{1,1},{2,1},{0,1},{1,1},{2,1},{3,1},{4,1},
    {0,0},{1,0},{2,0},{0,0},{0,0},{1,0}
};

static int place_c2(int *cells, int *cursor, int *phase, int width) {
    int lp = ((*phase) % 14 + 14) % 14;
    int tgt = C2L[lp].p;
    int bv = C2L[lp].b;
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

/*
 * Scan for C2 gliders by walking the tape in steps of 2 and detecting
 * phase-3 jumps. A minimum separation of 28 cells prevents double-counting.
 */
static int scan_c2(const int *cells, int width, int start, int end,
                   int *positions, int max_pos) {
    int count = 0, prev = -1, last = -100;
    for (int x = start; x < end; x += 2) {
        int ph = detect_phase(cells, x, width);
        if (prev >= 0 && ph >= 0 && ph != prev) {
            int diff = ((ph - prev) % 14 + 14) % 14;
            if (diff == 3 && x - last > 28) {
                if (positions && count < max_pos)
                    positions[count] = x;
                count++;
                last = x;
            }
        }
        if (ph >= 0)
            prev = ph;
    }
    return count;
}

int main(void) {
    tap_plan(4);

    int width = 60000;
    int margin = 15000;
    int *cells = malloc((size_t)width * sizeof(int));
    if (!cells) {
        fprintf(stderr, "# allocation failed\n");
        return 1;
    }

    int phase = 0;
    int cursor = 0;

    /* Left margin: pure ether */
    fill_ether(cells, 0, margin, 0);
    cursor = margin;

    /* 5 ossifier groups with inter-group gaps */
    int inter_gap = 14 * 15 + 5;  /* 215 cells between groups */
    for (int g = 0; g < 5; g++) {
        cursor = place_a4_group(cells, cursor, &phase, width);
        if (g < 4) {
            fill_ether(cells, cursor, cursor + inter_gap, phase);
            cursor += inter_gap;
        }
    }

    int ossifier_end = cursor;
    fprintf(stderr, "# Ossifier chain ends at %d, phase=%d\n",
            ossifier_end, phase);

    /*
     * Gap between ossifier chain and C2 tape data.
     * This must be large enough that the Ebar has time to cross the C2
     * and reach the ossifier before the rightward-moving A4s reach the C2.
     * A4 moves right at v=2/3, so the gap must satisfy:
     *   gap / (2/3) > (gap + crossing_gap) / (8/30)   [Ebar reaches first]
     * Any large gap works; the A4 never reaches the C2 if Ebar arrives first.
     */
    int ossifier_to_tape = 5000;
    fill_ether(cells, cursor, cursor + ossifier_to_tape, phase);
    cursor += ossifier_to_tape;

    /* Place 1 C2 glider (tape data = [1]) */
    int c2_pos = place_c2(cells, &cursor, &phase, width);
    fprintf(stderr, "# C2 placed at %d, phase now %d\n", c2_pos, phase);

    /*
     * Crossing gap between C2 and Ebar.
     * From test_ebar_c2_crossing, gap=86 is a known clean crossing gap
     * at left_phase 0. We need the gap to be phase-compatible with the
     * accumulated phase. The crossing gap works at multiples of 14 offsets,
     * so we pick 86 + 14*k to align with current phase.
     *
     * The base clean gaps have a period-14 structure. We use gap=86
     * (which is 86 mod 14 = 2) and adjust by adding multiples of 14.
     */
    int crossing_gap = 86;

    /*
     * Adjust crossing gap so the Ebar-to-ossifier distance has the right
     * phase offset for ossification. From test_ossifier, ossification
     * works at ebar_offset=6 mod 14. The total distance from the end of
     * the ossifier chain to the Ebar determines the offset.
     *
     * total_dist = ossifier_to_tape + (c2_pos - ossifier_end - ossifier_to_tape + cursor - c2_pos - 1) + crossing_gap + 1
     * We want total_dist mod 14 == 6.
     */
    int dist_so_far = cursor - ossifier_end;
    int need_mod = 6;
    int current_mod = (dist_so_far + crossing_gap) % 14;
    int adjust = ((need_mod - current_mod) % 14 + 14) % 14;
    crossing_gap += adjust;

    fprintf(stderr, "# Crossing gap: %d (adjusted by %d for ossifier phase)\n",
            crossing_gap, adjust);
    fprintf(stderr, "# Total Ebar-to-ossifier distance: %d, mod14=%d\n",
            dist_so_far + crossing_gap, (dist_so_far + crossing_gap) % 14);

    fill_ether(cells, cursor, cursor + crossing_gap, phase);
    cursor += crossing_gap;

    /* Place Ebar glider */
    while (ETHER[((cursor - phase) % 14 + 14) % 14] != 1) {
        cells[cursor] = ETHER[((cursor - phase) % 14 + 14) % 14];
        cursor++;
    }
    int ebar_pos = cursor;
    cells[cursor] = 1;
    cells[cursor + 1] = 0;
    cells[cursor + 2] = 0;
    phase += 7;
    cursor += 3;

    fprintf(stderr, "# Ebar placed at %d, phase now %d\n", ebar_pos, phase);

    /* Right margin: pure ether */
    fill_ether(cells, cursor, width, phase);

    /* Scan initial tape for C2 count */
    int init_pos[32];
    int init_c2 = scan_c2(cells, width, margin - 500, width - margin + 500,
                          init_pos, 32);
    fprintf(stderr, "#\n# Initial C2 count: %d\n", init_c2);
    for (int i = 0; i < init_c2; i++)
        fprintf(stderr, "#   C2 #%d at x ~ %d\n", i, init_pos[i]);

    tap_ok(init_c2 == 1, "initial tape encodes exactly 1 C2");

    /*
     * Evolve. The Ebar must:
     *   1. Cross the C2 (~crossing_gap * 30/8 gens)
     *   2. Travel the ossifier_to_tape distance (~5000 * 30/8 gens)
     *   3. Interact with the ossifier chain (a few hundred gens)
     * Total Ebar travel: crossing_gap + 5000 ~ 5100 cells at v=8/30
     * Time: ~5100 * 30/8 = ~19125 gens. Add settling time.
     */
    int ebar_travel = crossing_gap + ossifier_to_tape + 200;
    int gens = (ebar_travel * 30 / 8) + 3000;
    if (gens < 15000) gens = 15000;

    fprintf(stderr, "# Running %d generations on %d cells...\n", gens, width);

    Automaton *a = automaton_create_from_cells(cells, width);
    for (int g = 0; g < gens; g++)
        automaton_step(a);

    fprintf(stderr, "# Evolution complete at generation %d\n", a->generation);

    /* Check that glider structures persist (not total ether annihilation) */
    int safe_start = margin;
    int safe_end = width - margin;
    int non_ether = 0;
    for (int i = safe_start; i < safe_end; i++) {
        int match = 0;
        for (int p = 0; p < 14; p++) {
            int s = 0;
            for (int d = -3; d <= 3; d++) {
                int j = i + d;
                if (j >= 0 && j < width &&
                    a->cells[j] == ETHER[((j - p) % 14 + 14) % 14])
                    s++;
            }
            if (s >= 6) { match = 1; break; }
        }
        if (!match) non_ether++;
    }
    fprintf(stderr, "# Non-ether cells in safe zone: %d\n", non_ether);

    tap_ok(non_ether > 0, "glider structures persist after evolution");

    /* Scan final tape for C2 gliders */
    int final_pos[32];
    int final_c2 = scan_c2(a->cells, width, safe_start, safe_end,
                           final_pos, 32);
    fprintf(stderr, "#\n# Final C2 count: %d\n", final_c2);
    for (int i = 0; i < final_c2; i++)
        fprintf(stderr, "#   C2 #%d at x ~ %d\n", i, final_pos[i]);

    tap_ok(final_c2 >= 1, "at least one C2 survives after evolution");

    /*
     * The key test: did Rule 110 append a bit?
     * tape started as [1] (1 C2), production was [1] (1 Ebar).
     * After the Ebar crosses the C2 and gets ossified, we expect
     * the original C2 (displaced) plus a new C2 from ossification = 2 C2s.
     */
    tap_ok(final_c2 >= 2,
           "Rule 110 performed CTS append: 1 C2 became 2 C2s");

    if (final_c2 >= 2) {
        fprintf(stderr, "#\n# SUCCESS: Rule 110 autonomously computed "
                "the CTS append operation.\n");
        fprintf(stderr, "# Tape [1] + production [1] -> tape [1,1] "
                "(%d C2 gliders)\n", final_c2);
    } else {
        fprintf(stderr, "#\n# The append was not detected. Diagnostics:\n");
        fprintf(stderr, "# - Ebar travel distance: %d cells\n", ebar_travel);
        fprintf(stderr, "# - Generations run: %d\n", gens);
        fprintf(stderr, "# - Non-ether cells: %d\n", non_ether);
        fprintf(stderr, "# - Ossifier-to-Ebar mod14: %d\n",
                (dist_so_far + crossing_gap) % 14);
    }

    automaton_destroy(a);
    free(cells);

    return tap_finish();
}
