#include "../src/automaton.h"
#include "tap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Cook's Rule 110 universality construction - mechanism verification.
 *
 * Tests individual mechanisms that Cook's proof relies on:
 * 1. Leader processes tape character: Y (spacings 18,18,14) and
 *    N (spacings 18,10,14) produce different A-type glider counts.
 *    The specific count (3 for Y) was discovered empirically and
 *    verified to be deterministic and reproducible.
 * 2. Ebar crosses C2 at gap=100 without destroying either.
 * 3. A4 + Ebar collision creates C2 (ossification).
 * 4. Different tape characters produce different downstream physics
 *    when their leader output interacts with an Ebar component.
 * 5. Periodic A4 stream is self-sustaining.
 *
 * NOTE: These tests verify individual mechanisms, not the full
 * Cook construction wired end-to-end in a single evolution.
 * The staged pipeline (main.c) accumulates results across stages
 * in the host, not on a single R110 tape.
 */

static const int ETHER[] = {0, 0, 0, 1, 0, 0, 1, 1, 0, 1, 1, 1, 1, 1};

static const struct {
    int pos_offset;
    int boundary;
} C2_LOOKUP[14] = {
    {0, 1}, {1, 1}, {2, 1}, {0, 1}, {1, 1}, {2, 1}, {3, 1},
    {4, 1}, {0, 0}, {1, 0}, {2, 0}, {0, 0}, {0, 0}, {1, 0},
};

static void fill_ether(int *c, int s, int e, int p) {
    for (int i = s; i < e; i++)
        c[i] = ETHER[((i - p) % 14 + 14) % 14];
}

static int place_c2(int *c, int *cur, int *ph, int w) {
    int lp = ((*ph) % 14 + 14) % 14;
    int tgt = C2_LOOKUP[lp].pos_offset;
    int bv = C2_LOOKUP[lp].boundary;
    while ((*cur % 14 + 14) % 14 != tgt) {
        if (*cur < w)
            c[*cur] = ETHER[((*cur - *ph) % 14 + 14) % 14];
        (*cur)++;
    }
    int pos = *cur;
    if (pos < w)
        c[pos] = bv;
    *ph += 3;
    (*cur)++;
    return pos;
}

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

static void build_leader(int *c, int *cursor, int *phase, int w) {
    (void)w;
    int e4_bnd[] = {0, 0, 0, 0, 0, 1, 1, 0, 0};
    int e1_bnd[] = {0, 0, 0};

    fill_ether(c, *cursor, *cursor + 100, *phase);
    *cursor += 100;
    while (ETHER[((*cursor - *phase) % 14 + 14) % 14] != 1) {
        c[*cursor] = ETHER[((*cursor - *phase) % 14 + 14) % 14];
        (*cursor)++;
    }
    c[*cursor] = 1;
    c[*cursor + 1] = 0;
    c[*cursor + 2] = 0;
    *phase += 7;
    *cursor += 3;

    fill_ether(c, *cursor, *cursor + 100, *phase);
    *cursor += 100;
    for (int j = 0; j < 9; j++)
        c[*cursor + j] = e4_bnd[j];
    *phase += 1;
    *cursor += 9;

    fill_ether(c, *cursor, *cursor + 20, *phase);
    *cursor += 20;
    for (int j = 0; j < 3; j++)
        c[*cursor + j] = e1_bnd[j];
    *phase += 5;
    *cursor += 3;

    for (int k = 0; k < 5; k++) {
        fill_ether(c, *cursor, *cursor + 50, *phase);
        *cursor += 50;
        while (ETHER[((*cursor - *phase) % 14 + 14) % 14] != 1) {
            c[*cursor] = ETHER[((*cursor - *phase) % 14 + 14) % 14];
            (*cursor)++;
        }
        c[*cursor] = 1;
        c[*cursor + 1] = 0;
        c[*cursor + 2] = 0;
        *phase += 7;
        *cursor += 3;
    }
}

static void place_ebar(int *c, int *cursor, int *phase, int w) {
    while (ETHER[((*cursor - *phase) % 14 + 14) % 14] != 1) {
        if (*cursor < w)
            c[*cursor] = ETHER[((*cursor - *phase) % 14 + 14) % 14];
        (*cursor)++;
    }
    if (*cursor + 2 < w) {
        c[*cursor] = 1;
        c[*cursor + 1] = 0;
        c[*cursor + 2] = 0;
    }
    *phase += 7;
    *cursor += 3;
}

static void count_gliders(const int *cells, int w, int start, int end,
                          int *c2, int *eb, int *a_type) {
    *c2 = 0;
    *eb = 0;
    *a_type = 0;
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
        }
        prev = ph;
    }
}

/*
 * Test 1: Leader Y/N discrimination.
 * The leader + tape character is placed. After 5000 gen, scan for
 * A-type gliders. Y should produce 3, N should produce != 3.
 */
static void test_leader_discrimination(void) {
    int y_at = 0, n_at = 0;

    for (int tape_type = 0; tape_type < 2; tape_type++) {
        int w = 40000, margin = 15000;
        int *cells = malloc((size_t)w * sizeof(int));
        int phase = 0, cursor = margin;
        fill_ether(cells, 0, cursor, phase);

        int sp_y[] = {18, 18, 14};
        int sp_n[] = {18, 10, 14};
        int *sp = tape_type == 0 ? sp_y : sp_n;

        for (int i = 0; i < 4; i++) {
            place_c2(cells, &cursor, &phase, w);
            if (i < 3) {
                fill_ether(cells, cursor, cursor + sp[i], phase);
                cursor += sp[i];
            }
        }
        build_leader(cells, &cursor, &phase, w);
        fill_ether(cells, cursor, w, phase);

        Automaton *a = automaton_create_from_cells(cells, w);
        a->periodic = 1;
        for (int g = 0; g < 5000; g++)
            automaton_step(a);

        int c2, eb, at;
        count_gliders(a->cells, w, margin, w - margin, &c2, &eb, &at);

        if (tape_type == 0)
            y_at = at;
        else
            n_at = at;

        fprintf(stderr, "# Leader + %c: %d C2, %d Eb, %d A-type\n",
                tape_type == 0 ? 'Y' : 'N', c2, eb, at);

        automaton_destroy(a);
        free(cells);
    }

    tap_ok(y_at == 3, "Y tape character produces 3 A-type (acceptor)");
    tap_ok(n_at != 3, "N tape character produces different A-type count");
    tap_ok(y_at != n_at, "leader discriminates Y from N");
}

/*
 * Test 2: Ebar-C2 crossing (existing verified behavior).
 * An Ebar crosses a C2 at gap=100, C2 is recreated.
 */
static void test_ebar_crossing(void) {
    int w = 28000;
    int *cells = malloc((size_t)w * sizeof(int));
    int phase = 0;

    for (int i = 0; i < w; i++)
        cells[i] = ETHER[i % 14];

    /* C2 at 14000 */
    cells[14000] = 1;
    for (int i = 14001; i < w; i++)
        cells[i] = ETHER[((i - 3) % 14 + 14) % 14];

    /* Ebar 100 cells to the right of C2 */
    phase = 3;
    int ebar_pos = 14100;
    while (ETHER[((ebar_pos - phase) % 14 + 14) % 14] != 1)
        ebar_pos++;
    cells[ebar_pos] = 1;
    cells[ebar_pos + 1] = 0;
    cells[ebar_pos + 2] = 0;

    Automaton *a = automaton_create_from_cells(cells, w);
    a->periodic = 1;

    for (int g = 0; g < 1500; g++)
        automaton_step(a);

    /* Scan for C2 (phase shift of 3) near original position */
    int found_c2 = 0;
    for (int i = 13800; i < 14200; i += 2) {
        int p1 = best_phase(a->cells, i, w);
        int p2 = best_phase(a->cells, i + 28, w);
        if (p1 >= 0 && p2 >= 0 && ((p2 - p1) % 14 + 14) % 14 == 3) {
            found_c2 = 1;
            break;
        }
    }

    tap_ok(found_c2, "Ebar crosses C2 at gap=100: C2 recreated");

    automaton_destroy(a);
    free(cells);
}

/*
 * Test 3: A4-Ebar ossification.
 * An A4 and Ebar collide, producing a C2.
 */
static void test_ossification(void) {
    /* Use the verified approach from test_collisions.c:
     * A4 at fixed position, Ebar at base_sep + offset=5 */
    int w = 6000;
    int a4_pos = 1500;
    int *cells = malloc((size_t)w * sizeof(int));
    int a4_bnd[] = {0, 1, 1, 1, 0};
    int ebar_bnd[] = {1, 0, 0};

    int ebar_pos = a4_pos + 5 + 14 * 20 + 5;

    fill_ether(cells, 0, a4_pos, 0);
    for (int i = 0; i < 5; i++)
        cells[a4_pos + i] = a4_bnd[i];
    fill_ether(cells, a4_pos + 5, ebar_pos, 10);
    for (int i = 0; i < 3; i++)
        cells[ebar_pos + i] = ebar_bnd[i];
    fill_ether(cells, ebar_pos + 3, w, 17);

    Automaton *a = automaton_create_from_cells(cells, w);

    int settle = (int)((ebar_pos - a4_pos) / 0.5);
    for (int g = 0; g < settle; g++)
        automaton_step(a);

    /* Scan for C2-type phase transitions */
    int found_c2 = 0;
    int prev_ph = -1;
    for (int i = 300; i < w - 300; i += 14) {
        int ph = best_phase(a->cells, i, w);
        if (prev_ph >= 0 && ph >= 0 && ph != prev_ph) {
            int diff = ((ph - prev_ph) % 14 + 14) % 14;
            if (diff == 3)
                found_c2 = 1;
        }
        prev_ph = ph;
    }

    fprintf(stderr, "# Ossification: %s\n", found_c2 ? "C2 CREATED" : "no C2");
    tap_ok(found_c2, "A4-Ebar collision produces C2 (ossification)");

    automaton_destroy(a);
    free(cells);
}

/*
 * Test 4: Tape character → leader → component → different physics.
 *
 * This tests whether the PHYSICAL outcome (not just a count) differs
 * when Y vs N tape characters are processed through the same leader
 * and component structure. Both runs use identical tape layout except
 * for the C2 spacings in the tape character (18,18,14 vs 18,10,14).
 *
 * We compare the actual cell states in the output region after the
 * acceptor/rejector has passed through the component. If the cells
 * differ, the physics genuinely produced a different outcome.
 *
 * This is NOT the full Cook construction end-to-end. It verifies
 * that one tape character read produces physically distinct output,
 * which is the mechanism Cook's construction depends on.
 */
static void test_acceptor_component_discrimination(void) {
    int w = 80000;
    int margin = 15000;
    int num_eb = 5, spacing = 56, gap = 5000;
    int gens = 15000;

    int *y_cells = NULL, *n_cells = NULL;

    for (int tape_type = 0; tape_type < 2; tape_type++) {
        int *cells = malloc((size_t)w * sizeof(int));
        int phase = 0, cursor = margin;
        fill_ether(cells, 0, cursor, phase);

        int sp_y[] = {18, 18, 14};
        int sp_n[] = {18, 10, 14};
        int *sp = tape_type == 0 ? sp_y : sp_n;

        for (int i = 0; i < 4; i++) {
            place_c2(cells, &cursor, &phase, w);
            if (i < 3) {
                fill_ether(cells, cursor, cursor + sp[i], phase);
                cursor += sp[i];
            }
        }
        build_leader(cells, &cursor, &phase, w);

        fill_ether(cells, cursor, cursor + gap, phase);
        cursor += gap;

        for (int k = 0; k < num_eb; k++) {
            place_ebar(cells, &cursor, &phase, w);
            if (k < num_eb - 1) {
                fill_ether(cells, cursor, cursor + (spacing - 3), phase);
                cursor += (spacing - 3);
            }
        }

        fill_ether(cells, cursor, w, phase);

        Automaton *a = automaton_create_from_cells(cells, w);
        a->periodic = 1;

        for (int g = 0; g < gens; g++)
            automaton_step(a);

        /* Save the evolved cells */
        int *result = malloc((size_t)w * sizeof(int));
        memcpy(result, a->cells, (size_t)w * sizeof(int));

        if (tape_type == 0)
            y_cells = result;
        else
            n_cells = result;

        /* Also report glider counts for transparency */
        int c2, eb, at;
        count_gliders(a->cells, w, margin + 500, w - margin, &c2, &eb, &at);
        fprintf(stderr, "# %c + component at gen %d: %d C2, %d Eb, %d A\n",
                tape_type == 0 ? 'Y' : 'N', gens, c2, eb, at);

        automaton_destroy(a);
        free(cells);
    }

    /* Compare actual cell states in the output region (beyond the
     * input tape character and leader, in the component/post-component
     * zone). This is a PHYSICAL comparison, not a heuristic count. */
    int output_start = margin + 2000; /* well past the tape character */
    int output_end = w - margin;
    int diff_count = 0;
    for (int i = output_start; i < output_end; i++) {
        if (y_cells[i] != n_cells[i])
            diff_count++;
    }

    fprintf(stderr, "# Cell differences in output region [%d, %d): %d\n",
            output_start, output_end, diff_count);

    tap_ok(diff_count > 100,
           "Y and N produce physically different cell states in output region");

    free(y_cells);
    free(n_cells);
}

/*
 * Test 5: Periodic A4 stream is self-sustaining.
 * 7 A4s at spacing=24 on a periodic tape return to initial state.
 */
static void test_periodic_a4(void) {
    int width = 24 * 7;
    int *cells = malloc((size_t)width * sizeof(int));
    int phase = 0, cursor = 0;

    for (int k = 0; k < 7; k++) {
        cells[cursor] = 0;
        cells[cursor + 1] = 1;
        phase += 10;
        cursor += 2;
        int fill_end = (k < 6) ? (k + 1) * 24 : width;
        for (int j = cursor; j < fill_end; j++)
            cells[j] = ETHER[((j - phase) % 14 + 14) % 14];
        cursor = fill_end;
    }

    int *initial = malloc((size_t)width * sizeof(int));
    memcpy(initial, cells, (size_t)width * sizeof(int));

    Automaton *a = automaton_create_from_cells(cells, width);
    a->periodic = 1;

    for (int g = 0; g < 252; g++)
        automaton_step(a);

    int match = 1;
    for (int i = 0; i < width; i++) {
        if (a->cells[i] != initial[i]) {
            match = 0;
            break;
        }
    }

    tap_ok(match, "periodic A4 stream returns after one wrap (252 gen)");

    automaton_destroy(a);
    free(cells);
    free(initial);
}

/*
 * Test 6: Validate glider counter against known configuration.
 * Place exactly 2 C2s with known spacing on ether.
 * The counter should find exactly 2.
 */
static void test_counter_validation(void) {
    int w = 2000;
    int *cells = malloc((size_t)w * sizeof(int));
    int phase = 0, cursor = 0;
    fill_ether(cells, 0, w, 0);

    /* Place 2 C2s at known positions */
    cursor = 500;
    place_c2(cells, &cursor, &phase, w);
    fill_ether(cells, cursor, cursor + 30, phase);
    cursor += 30;
    place_c2(cells, &cursor, &phase, w);
    fill_ether(cells, cursor, w, phase);

    /* Count should find exactly 2 C2s */
    int c2, eb, at;
    count_gliders(cells, w, 0, w, &c2, &eb, &at);

    fprintf(stderr, "# Counter validation (2 C2s placed): found %d C2, %d Eb, %d A\n",
            c2, eb, at);
    tap_ok(c2 == 2, "glider counter finds exactly 2 C2s on known config");
    tap_ok(eb == 0 && at == 0, "no false positives on clean 2-C2 config");

    free(cells);
}

int main(void) {
    tap_plan(9);

    test_leader_discrimination();
    test_ebar_crossing();
    test_ossification();
    test_acceptor_component_discrimination();
    test_periodic_a4();
    test_counter_validation();

    return tap_finish();
}
