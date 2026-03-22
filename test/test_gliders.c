#include "../src/automaton.h"
#include "../src/compiler.h"
#include "../src/gliders.h"
#include "../src/stack_lang.h"
#include "tap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const int ETHER[] = {0, 0, 0, 1, 0, 0, 1, 1, 0, 1, 1, 1, 1, 1};

/*
 * Check if cells match ether at a given phase in a region safe from
 * boundary effects. margin = generations run (speed-of-light boundary).
 */
static int check_region(const int *cells, const int *ref, int start, int end) {
    for (int i = start; i < end; i++) {
        if (cells[i] != ref[i])
            return 0;
    }
    return 1;
}

static void test_ether_periodic(void) {
    /* Use wide tape, check only the center (safe from boundary effects) */
    int width = 2200;
    int gens = 1001; /* 143 * 7 = 1001, exact multiple of ether temporal period */
    int margin = gens + 50;

    int *cells = malloc((size_t)width * sizeof(int));
    gliders_fill_ether(cells, width);

    int *initial = malloc((size_t)width * sizeof(int));
    memcpy(initial, cells, (size_t)width * sizeof(int));

    Automaton *a = automaton_create_from_cells(cells, width);
    for (int g = 0; g < gens; g++)
        automaton_step(a);

    tap_ok(check_region(a->cells, initial, margin, width - margin),
           "ether periodic after 1001 generations (center region)");

    automaton_destroy(a);
    free(cells);
    free(initial);
}

static void test_single_c2_stable(void) {
    int width = 1600;
    int gens = 700;
    int margin = gens + 50;
    /* C2 must be placed at ether-period-aligned position (pos%14==0) */
    int pos = (width / 2 / 14) * 14;

    int *cells = malloc((size_t)width * sizeof(int));
    for (int i = 0; i < pos; i++)
        cells[i] = ETHER[i % 14];
    cells[pos] = 1;
    for (int i = pos + 1; i < width; i++)
        cells[i] = ETHER[((i - 3) % 14 + 14) % 14];

    int *initial = malloc((size_t)width * sizeof(int));
    memcpy(initial, cells, (size_t)width * sizeof(int));

    Automaton *a = automaton_create_from_cells(cells, width);
    for (int g = 0; g < gens; g++)
        automaton_step(a);

    tap_ok(check_region(a->cells, initial, margin, width - margin),
           "single C2 glider stable over 700 generations");

    automaton_destroy(a);
    free(cells);
    free(initial);
}

/*
 * Search for which C2-to-C2 spacings are stable.
 * C2 has ether width 3, so consecutive C2s accumulate phase offset.
 * Spacing must allow the ether between them to tile correctly.
 */
static void test_c2_spacings(void) {
    int width = 800;
    int gens = 350;
    int margin = 50;
    int pos1 = width / 2 - 50;

    /* Test a range of spacings to find which ones are stable */
    int stable_count = 0;
    int first_stable = -1;
    int second_stable = -1;

    for (int spacing = 2; spacing <= 56; spacing += 2) {
        int pos2 = pos1 + 1 + spacing;
        if (pos2 + 1 >= width - margin)
            break;

        int *cells = malloc((size_t)width * sizeof(int));
        for (int i = 0; i < pos1; i++)
            cells[i] = ETHER[i % 14];
        cells[pos1] = 1;
        for (int i = pos1 + 1; i < pos2; i++)
            cells[i] = ETHER[((i - 3) % 14 + 14) % 14];
        cells[pos2] = 1;
        for (int i = pos2 + 1; i < width; i++)
            cells[i] = ETHER[((i - 6) % 14 + 14) % 14];

        int *initial = malloc((size_t)width * sizeof(int));
        memcpy(initial, cells, (size_t)width * sizeof(int));

        Automaton *a = automaton_create_from_cells(cells, width);
        for (int g = 0; g < gens; g++)
            automaton_step(a);

        int stable = check_region(a->cells, initial, margin, width - margin);

        if (stable) {
            stable_count++;
            if (first_stable < 0)
                first_stable = spacing;
            else if (second_stable < 0)
                second_stable = spacing;
            fprintf(stderr, "# C2 spacing %d: STABLE\n", spacing);
        }

        automaton_destroy(a);
        free(cells);
        free(initial);
    }

    tap_ok(stable_count >= 2,
           "found at least 2 stable C2 spacings for data encoding");
    tap_ok(first_stable != second_stable,
           "two different stable spacings can encode 0 and 1");

    fprintf(stderr, "# First stable spacing: %d\n", first_stable);
    fprintf(stderr, "# Second stable spacing: %d\n", second_stable);
}

static void test_a_glider_moves(void) {
    int width = 1600;
    int gens = 300;
    int displacement = 200;
    int margin = gens + 50;
    int pos = width / 2;

    int *cells = malloc((size_t)width * sizeof(int));
    for (int i = 0; i < pos; i++)
        cells[i] = ETHER[i % 14];
    cells[pos] = 0;
    for (int i = pos + 1; i < width; i++)
        cells[i] = ETHER[((i - 6) % 14 + 14) % 14];

    int *initial = malloc((size_t)width * sizeof(int));
    memcpy(initial, cells, (size_t)width * sizeof(int));

    Automaton *a = automaton_create_from_cells(cells, width);
    for (int g = 0; g < gens; g++)
        automaton_step(a);

    /* After 300 gen (100 periods), A should shift right 200 */
    int match = 1;
    for (int i = margin; i < width - margin - displacement; i++) {
        if (a->cells[i + displacement] != initial[i]) {
            match = 0;
            break;
        }
    }

    tap_ok(match, "A glider moves right 200 cells in 300 generations");

    automaton_destroy(a);
    free(cells);
    free(initial);
}

static void test_ebar_glider_moves(void) {
    int width = 400;
    int gens = 30;
    int displacement = 8;
    int margin = gens + 20;
    /* Place at ether-aligned position */
    int pos = (width / 2 / 14) * 14;

    int *cells = malloc((size_t)width * sizeof(int));
    for (int i = 0; i < pos; i++)
        cells[i] = ETHER[i % 14];
    cells[pos] = 1;
    cells[pos + 1] = 0;
    cells[pos + 2] = 0;
    for (int i = pos + 3; i < width; i++)
        cells[i] = ETHER[((i - 7) % 14 + 14) % 14];

    int *initial = malloc((size_t)width * sizeof(int));
    memcpy(initial, cells, (size_t)width * sizeof(int));

    Automaton *a = automaton_create_from_cells(cells, width);
    for (int g = 0; g < gens; g++)
        automaton_step(a);

    /* After 30 gen (1 period), Ē should shift left 8 */
    int match = 1;
    for (int i = margin; i < width - margin; i++) {
        if (a->cells[i - displacement] != initial[i]) {
            match = 0;
            break;
        }
    }

    tap_ok(match, "Ebar glider moves left 8 cells in 30 generations");

    automaton_destroy(a);
    free(cells);
    free(initial);
}

static void test_r110_encoding(void) {
    Instruction code[] = {
        {OP_PUSH, 2},
        {OP_PUSH, 3},
        {OP_ADD, 0},
        {OP_HALT, 0},
    };
    CompileResult *cr = compile_to_cts(code, 4);
    tap_ok(cr != NULL, "CTS compiled for R110 encoding");

    R110Encoding *enc = encode_cts_to_r110(cr->cts);
    tap_ok(enc != NULL, "R110 encoding created");
    tap_ok(enc->width > 0 && enc->cts_data_len == 28, "R110 tape dimensions correct");

    Automaton *a = automaton_create_from_cells(enc->cells, enc->width);
    tap_ok(a != NULL, "automaton created from R110 encoding");

    for (int g = 0; g < 100; g++)
        automaton_step(a);
    tap_ok(a->generation == 100, "R110 automaton ran 100 generations");

    automaton_destroy(a);
    r110_encoding_destroy(enc);
    compile_result_destroy(cr);
}

int main(void) {
    tap_plan(12);

    test_ether_periodic();
    test_single_c2_stable();
    test_c2_spacings();
    test_a_glider_moves();
    test_ebar_glider_moves();
    test_r110_encoding();

    return tap_finish();
}
