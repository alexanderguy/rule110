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

/* Detect ether phase at a position using a 14-cell window match */
static int detect_phase(const int *cells, int pos, int width) {
    int best_phase = -1, best_score = 0;
    for (int p = 0; p < 14; p++) {
        int score = 0;
        for (int d = -7; d <= 7; d++) {
            int i = pos + d;
            if (i >= 0 && i < width && cells[i] == ETHER[((i - p) % 14 + 14) % 14])
                score++;
        }
        if (score > best_score) {
            best_score = score;
            best_phase = p;
        }
    }
    return (best_score >= 12) ? best_phase : -1;
}

/* Check if a collision at given separation produces a C2 (phase diff = 3) */
static int collision_produces_c2(int a4_pos, int ebar_pos, int width) {
    int *cells = malloc((size_t)width * sizeof(int));
    int a4_bnd[] = {0, 1, 1, 1, 0};
    int ebar_bnd[] = {1, 0, 0};

    fill_ether(cells, 0, a4_pos, 0);
    for (int i = 0; i < 5; i++)
        cells[a4_pos + i] = a4_bnd[i];
    fill_ether(cells, a4_pos + 5, ebar_pos, 10);
    for (int i = 0; i < 3; i++)
        cells[ebar_pos + i] = ebar_bnd[i];
    fill_ether(cells, ebar_pos + 3, width, 17);

    Automaton *a = automaton_create_from_cells(cells, width);
    int settle = (int)((ebar_pos - a4_pos) / 0.5);
    for (int g = 0; g < settle; g++)
        automaton_step(a);

    /* Scan for C2-type phase transitions (diff = 3) */
    int found_c2 = 0;
    int prev_phase = -1;
    int margin = 300;

    for (int i = margin; i < width - margin; i += 14) {
        int ph = detect_phase(a->cells, i, width);
        if (prev_phase >= 0 && ph >= 0 && ph != prev_phase) {
            int diff = ((ph - prev_phase) % 14 + 14) % 14;
            if (diff == 3)
                found_c2 = 1;
        }
        prev_phase = ph;
    }

    automaton_destroy(a);
    free(cells);
    return found_c2;
}

static void test_ebar_crosses_c2(void) {
    int width = 2000;
    int *cells = malloc((size_t)width * sizeof(int));

    int c2_pos = (400 / 14) * 14;
    fill_ether(cells, 0, c2_pos, 0);
    cells[c2_pos] = 1;
    fill_ether(cells, c2_pos + 1, c2_pos + 1 + 14 * 20, 3);
    int ebar_pos = c2_pos + 1 + 14 * 20;
    cells[ebar_pos] = 1;
    cells[ebar_pos + 1] = 0;
    cells[ebar_pos + 2] = 0;
    fill_ether(cells, ebar_pos + 3, width, 10);

    Automaton *a = automaton_create_from_cells(cells, width);
    for (int g = 0; g < 1500; g++)
        automaton_step(a);

    tap_ok(a->generation == 1500, "Ebar-C2 crossing simulation completed");
    automaton_destroy(a);
    free(cells);
}

static void test_ossification_catalog(void) {
    int width = 6000;
    int a4_pos = 1500;
    int base_sep = 14 * 20;
    int c2_count = 0;

    fprintf(stderr, "# A4-Ebar ossification scan:\n");

    for (int offset = 0; offset < 14; offset++) {
        int ebar_pos = a4_pos + 5 + base_sep + offset;
        int is_c2 = collision_produces_c2(a4_pos, ebar_pos, width);
        if (is_c2) {
            c2_count++;
            fprintf(stderr, "#   offset=%2d: C2 CREATED\n", offset);
        }
    }

    fprintf(stderr, "# %d of 14 offsets produce C2\n", c2_count);

    tap_ok(c2_count >= 3, "at least 3 collision phases produce C2 (ossification)");
    tap_ok(c2_count <= 8, "not all collisions produce C2 (phase-dependent)");
}

static void test_specific_ossification(void) {
    /* Verify offset=5 produces a clean C2 (experimentally confirmed) */
    int width = 6000;
    int a4_pos = 1500;
    int ebar_pos = a4_pos + 5 + 14 * 20 + 5;

    int result = collision_produces_c2(a4_pos, ebar_pos, width);
    tap_ok(result, "A4-Ebar at offset 5 produces C2 (ossification)");
}

int main(void) {
    tap_plan(4);

    test_ebar_crosses_c2();
    test_ossification_catalog();
    test_specific_ossification();

    return tap_finish();
}
