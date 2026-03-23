#include "../src/automaton.h"
#include "tap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Martinez CTS-in-R110: track actual computation.
 *
 * The IC encodes a cyclic tag system. The CTS data word is 170 cells
 * (line 94 of ctsR110.txt) located in the center of the 65,922-cell tape.
 * The left part (5864 cells) contains Ebar blocks encoding the CTS
 * production rules. The right part is ether + A4 ossifier packages.
 *
 * To verify computation, we track:
 * 1. Phase transition patterns in the data region over time
 * 2. Whether glider activity moves through the tape systematically
 * 3. Whether the Ebar block pattern changes (bits being read/written)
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
                          int *c2, int *eb, int *a_type, int *other) {
    *c2 = 0;
    *eb = 0;
    *a_type = 0;
    *other = 0;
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
            else
                (*other)++;
        }
        prev = ph;
    }
}

/*
 * Count non-ether cells in a region (cells that differ from any
 * ether phase). This measures "activity" without classifying gliders.
 */
static int count_non_ether(const int *cells, int w, int start, int end) {
    int count = 0;
    for (int i = start; i < end; i++) {
        int is_ether = 0;
        for (int p = 0; p < 14; p++) {
            /* Check 7 surrounding cells for phase p match */
            int match = 0;
            for (int d = -3; d <= 3; d++) {
                int j = i + d;
                if (j >= 0 && j < w && cells[j] == ETHER[((j - p) % 14 + 14) % 14])
                    match++;
            }
            if (match >= 6) {
                is_ether = 1;
                break;
            }
        }
        if (!is_ether)
            count++;
    }
    return count;
}

/*
 * Track the computation by probing multiple tape regions over time.
 *
 * Regions:
 *   Left (0-7000): A4 ossifier packages (should remain stable)
 *   Data left (7000-33000): Ebar blocks + CTS data region
 *   Data center (33000-40000): CTS initial data (170 cells + ether)
 *   Data right (40000-60000): Right production rules
 *   Right (60000-65922): Ether tail
 */
static void test_computation_tracking(void) {
    int w = MARTINEZ_WIDTH;
    int *cells = malloc((size_t)w * sizeof(int));
    memcpy(cells, MARTINEZ_IC, (size_t)w * sizeof(int));

    Automaton *a = automaton_create_from_cells(cells, w);
    a->periodic = 0;

    /* Log probes to stderr */
    fprintf(stderr, "# Martinez IC computation tracking (%d cells)\n", w);
    fprintf(stderr, "# gen   | left C2/Eb/A | data C2/Eb/A | right C2/Eb/A | non-ether\n");

    /* Record initial non-ether pattern in data region for comparison */
    int *initial_cells = malloc((size_t)w * sizeof(int));
    memcpy(initial_cells, MARTINEZ_IC, (size_t)w * sizeof(int));

    int prev_data_ne = count_non_ether(MARTINEZ_IC, w, 7000, 40000);
    int activity_changed = 0;
    int peak_data_eb = 0;

    int gen = 0;
    int max_gen = 50000;
    int probe_interval = 2000;

    /* Initial probe */
    {
        int c2, eb, at, ot;
        count_gliders(a->cells, w, 0, 7000, &c2, &eb, &at, &ot);
        int c2d, ebd, atd, otd;
        count_gliders(a->cells, w, 7000, 40000, &c2d, &ebd, &atd, &otd);
        int c2r, ebr, atr, otr;
        count_gliders(a->cells, w, 40000, w, &c2r, &ebr, &atr, &otr);
        int ne = count_non_ether(a->cells, w, 7000, 40000);
        fprintf(stderr, "# %5d | %3d/%3d/%3d  | %3d/%3d/%3d  | %3d/%3d/%3d  | %5d\n",
                gen, c2, eb, at, c2d, ebd, atd, c2r, ebr, atr, ne);
    }

    while (gen < max_gen) {
        for (int g = 0; g < probe_interval; g++) {
            automaton_step(a);
            gen++;
        }

        int c2, eb, at, ot;
        count_gliders(a->cells, w, 0, 7000, &c2, &eb, &at, &ot);
        int c2d, ebd, atd, otd;
        count_gliders(a->cells, w, 7000, 40000, &c2d, &ebd, &atd, &otd);
        int c2r, ebr, atr, otr;
        count_gliders(a->cells, w, 40000, w, &c2r, &ebr, &atr, &otr);
        int ne = count_non_ether(a->cells, w, 7000, 40000);

        fprintf(stderr, "# %5d | %3d/%3d/%3d  | %3d/%3d/%3d  | %3d/%3d/%3d  | %5d\n",
                gen, c2, eb, at, c2d, ebd, atd, c2r, ebr, atr, ne);

        if (ebd > peak_data_eb)
            peak_data_eb = ebd;

        if (ne != prev_data_ne)
            activity_changed = 1;
        prev_data_ne = ne;
    }

    /* Compare evolved tape to initial in the data region */
    int data_diffs = 0;
    for (int i = 7000; i < 40000; i++) {
        if (a->cells[i] != initial_cells[i])
            data_diffs++;
    }

    fprintf(stderr, "# Data region cell differences after %d gen: %d\n",
            max_gen, data_diffs);
    fprintf(stderr, "# Peak Ebar count in data region: %d\n", peak_data_eb);

    tap_ok(activity_changed, "data region shows changing activity over time");
    tap_ok(data_diffs > 100, "data region physically changed from initial state");

    automaton_destroy(a);
    free(cells);
    free(initial_cells);
}

/*
 * Extract one Ebar block from Martinez's IC and test it in isolation.
 *
 * The first SepInit + 1Blo_EbarP block occupies cells [107-493]
 * of the left part data. The left part starts after the A4 packages
 * and ether gaps -- we need to find its absolute position in the
 * full IC.
 */
static void test_ebar_block_isolation(void) {
    int w = MARTINEZ_WIDTH;

    /* The left part data starts after all the A4 packages and ether.
     * From the file structure:
     *   Lines 18-90: A4 packages + ether = ~50000 cells
     *   Line 94: CTS initial data = 170 cells
     *   Line 99: left part data = 5864 cells
     * Total before left part: ~50000 + 170 = ~50170
     *
     * But the file concatenates everything. Let me find the left part
     * data by matching its first few cells in the full IC. */

    /* First 20 cells of left part data (from our analysis) */
    int left_part_start_pattern[] = {
        1,1,1,1,1,0,0,0,1,0,0,1,1,0,0,1,0,0,0,1
    };

    int left_part_offset = -1;
    for (int i = 40000; i < w - 20; i++) {
        int match = 1;
        for (int j = 0; j < 20; j++) {
            if (MARTINEZ_IC[i + j] != left_part_start_pattern[j]) {
                match = 0;
                break;
            }
        }
        if (match) {
            left_part_offset = i;
            break;
        }
    }

    if (left_part_offset < 0) {
        fprintf(stderr, "# Could not find left part data in IC\n");
        tap_ok(0, "found left part data offset");
        return;
    }

    fprintf(stderr, "# Left part data starts at IC offset %d\n", left_part_offset);

    /* Extract the first SepInit + 1Blo_EbarP block (cells 107-493 of left part) */
    int block_start = left_part_offset + 107;
    int block_end = left_part_offset + 493;
    int block_len = block_end - block_start;

    fprintf(stderr, "# Extracting Ebar block [%d-%d] (%d cells)\n",
            block_start, block_end, block_len);

    /* Place it on an ether background */
    int test_w = block_len + 2000; /* 1000 ether on each side */
    int *test_cells = malloc((size_t)test_w * sizeof(int));

    /* Fill with ether at the phase matching the block's left edge */
    int left_phase = best_phase(MARTINEZ_IC, block_start - 7, w);
    fprintf(stderr, "# Block left edge phase: %d\n", left_phase);

    for (int i = 0; i < test_w; i++)
        test_cells[i] = ETHER[((i - left_phase) % 14 + 14) % 14];

    /* Place the block */
    int offset = 1000;
    for (int i = 0; i < block_len; i++)
        test_cells[offset + i] = MARTINEZ_IC[block_start + i];

    /* Evolve and check stability */
    Automaton *a = automaton_create_from_cells(test_cells, test_w);
    a->periodic = 0;

    /* Check at multiple timepoints */
    int survived = 0;
    for (int g = 0; g < 5000; g++)
        automaton_step(a);

    int c2, eb, at, ot;
    count_gliders(a->cells, test_w, 200, test_w - 200, &c2, &eb, &at, &ot);
    fprintf(stderr, "# Isolated block after 5000 gen: %d C2, %d Eb, %d A, %d other\n",
            c2, eb, at, ot);

    /* The block should produce some recognizable glider activity */
    survived = (c2 + eb + at > 0);

    /* Run longer */
    for (int g = 0; g < 10000; g++)
        automaton_step(a);

    count_gliders(a->cells, test_w, 200, test_w - 200, &c2, &eb, &at, &ot);
    fprintf(stderr, "# Isolated block after 15000 gen: %d C2, %d Eb, %d A, %d other\n",
            c2, eb, at, ot);

    tap_ok(survived, "extracted Ebar block produces glider activity in isolation");

    automaton_destroy(a);
    free(test_cells);
}

int main(void) {
    tap_plan(3);

    test_ebar_block_isolation();
    test_computation_tracking();

    return tap_finish();
}
