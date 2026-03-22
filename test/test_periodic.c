#include "../src/automaton.h"
#include "tap.h"
#include <stdlib.h>
#include <string.h>

static const int ETHER[] = {0, 0, 0, 1, 0, 0, 1, 1, 0, 1, 1, 1, 1, 1};

static void fill_ether(int *cells, int width) {
    for (int i = 0; i < width; i++)
        cells[i] = ETHER[i % 14];
}

static void test_periodic_ether(void) {
    /* Pure ether with periodic boundaries must return to itself
     * after exactly 7 generations (the ether temporal period). */
    int width = 14 * 20; /* 280 cells = 20 ether periods */
    int *cells = malloc((size_t)width * sizeof(int));
    fill_ether(cells, width);

    int *initial = malloc((size_t)width * sizeof(int));
    memcpy(initial, cells, (size_t)width * sizeof(int));

    Automaton *a = automaton_create_from_cells(cells, width);
    a->periodic = 1;

    for (int g = 0; g < 7; g++)
        automaton_step(a);

    int match = 1;
    for (int i = 0; i < width; i++) {
        if (a->cells[i] != initial[i]) {
            match = 0;
            break;
        }
    }

    tap_ok(match, "periodic ether returns to itself after 7 generations");

    /* Run 7000 generations (1000 full cycles) and verify */
    for (int g = 7; g < 7000; g++)
        automaton_step(a);

    match = 1;
    for (int i = 0; i < width; i++) {
        if (a->cells[i] != initial[i]) {
            match = 0;
            break;
        }
    }

    tap_ok(match, "periodic ether stable after 7000 generations");

    automaton_destroy(a);
    free(cells);
    free(initial);
}

static void test_periodic_c2_stable(void) {
    /* A single C2 on a periodic ether tape must persist forever.
     * Width must be multiple of 14 AND the C2 phase shift (3) must
     * divide evenly: need width that's a multiple of lcm(14, 3*k).
     * Actually: the C2 shifts the ether phase by 3. For the tape to
     * tile periodically with ONE C2, we need the total phase shift
     * (3) to equal 0 mod 14. That requires... it can't tile with
     * just one C2. We need multiple C2s whose widths sum to 0 mod 14.
     *
     * Simplest: no C2 width constraint with periodic boundaries if
     * we DON'T require the ether to tile perfectly. The C2 is a
     * localized defect; the ether on both sides just needs to be
     * consistent locally.
     *
     * Actually the easiest test: place a C2 on a periodic tape where
     * the phase transition wraps correctly. The C2 shifts phase by 3.
     * If the tape has width W, the ether to the right of the C2 is
     * at phase 3. When it wraps to the left edge, it must match
     * phase 0 (the left side of the C2). So we need the right-edge
     * ether (phase 3 at position W-1) to wrap to position 0 where
     * the ether is phase 0. That's a phase mismatch of 3 at the
     * wrap point -- which IS another C2!
     *
     * So a periodic tape with one C2 automatically has a SECOND C2
     * at the wrap boundary. This means the minimum periodic tape
     * has 2 C2s, each contributing phase shift 3, for a total of
     * 6 mod 14. Still doesn't tile to 0.
     *
     * For clean tiling: need k C2s where 3k = 0 mod 14.
     * gcd(3,14)=1, so k must be a multiple of 14.
     * That's 14 C2s minimum -- too many.
     *
     * Alternative: just test that the C2 persists on a large enough
     * periodic tape where the wrap boundary is far away and doesn't
     * interfere within the test duration.
     */
    /* Two C2s on a periodic tape: one at position A, one at position B.
     * Phase 0 ether from 0..A, phase 3 from A+1..B, phase 6 from B+1..end.
     * For the wrap to be clean: phase 6 at the end must connect to phase 0
     * at the start. Phase 6 → phase 0 = phase shift of 8 mod 14.
     * That's NOT a C2 (width 3). It's a different glider width.
     *
     * For clean wrapping with 2 C2s (total phase shift 6):
     * Need 6 mod 14 = 6 at the wrap. That's not 0 -- still mismatched.
     *
     * For clean wrapping: total phase shift must be 0 mod 14.
     * With C2 width 3: need k C2s where 3k ≡ 0 mod 14.
     * Since gcd(3,14)=1: k must be multiple of 14.
     *
     * Use k=14 C2s. Or just use a wide enough tape that the wrap
     * perturbation doesn't reach the C2 during the test. */
    int width = 14 * 2000; /* 28000 cells -- wrap is 14000 cells away */
    int *cells = malloc((size_t)width * sizeof(int));

    for (int i = 0; i < width; i++)
        cells[i] = ETHER[i % 14];

    /* C2 at position 14000 (center of tape) */
    cells[14000] = 1;
    for (int i = 14001; i < width; i++)
        cells[i] = ETHER[((i - 3) % 14 + 14) % 14];

    int *initial = malloc((size_t)width * sizeof(int));
    memcpy(initial, cells, (size_t)width * sizeof(int));

    Automaton *a = automaton_create_from_cells(cells, width);
    a->periodic = 1;

    /* Run 700 generations (100 ether periods) */
    for (int g = 0; g < 700; g++)
        automaton_step(a);

    /* Check: cells near the C2 (far from wrap boundary) match initial */
    int match = 1;
    for (int i = 13900; i < 14100; i++) {
        if (a->cells[i] != initial[i]) {
            match = 0;
            break;
        }
    }

    tap_ok(match, "C2 on periodic tape stable for 700 generations");

    /* Run much longer -- 7000 generations */
    for (int g = 700; g < 7000; g++)
        automaton_step(a);

    match = 1;
    for (int i = 13900; i < 14100; i++) {
        if (a->cells[i] != initial[i]) {
            match = 0;
            break;
        }
    }

    tap_ok(match, "C2 on periodic tape stable for 7000 generations");

    automaton_destroy(a);
    free(cells);
    free(initial);
}

static void test_periodic_a4(void) {
    /* A4 on a periodic tape: does it persist forever?
     * The A4 moves right at 2/3 cells/gen. On a periodic tape of
     * width W, it wraps every W/(2/3) = 1.5W generations.
     * After wrapping, it must be at the same phase to persist.
     *
     * A4 has width 10. For phase-coherent wrapping:
     * After crossing W cells, the phase shift is 10 * (W / distance_per_A4).
     * But there's only ONE A4 on the tape. It moves right, wraps,
     * and encounters itself. The tape width W must satisfy:
     *   - W is a multiple of 14 (ether period)
     *   - The A4 at its new position after wrapping is at a valid pos%14
     *
     * With W=14k: the A4 starts at pos P, wraps to pos P (same position).
     * After 3 gen it shifts +2 cells. After 3*7k gen = 21k gen, it has
     * shifted 2*7k = 14k = W cells -- one full wrap. It returns to
     * position P. The ether has period 7 in time. 21k / 7 = 3k ether
     * periods. So if 3k is integer (always true), the A4 returns to
     * its exact initial configuration after 21k generations.
     *
     * Use W = 42*7 = 294. 7 A4s, spaced 42 cells apart. */
    int width = 42 * 7;
    int *cells = malloc((size_t)width * sizeof(int));
    for (int i = 0; i < width; i++)
        cells[i] = ETHER[i % 14];

    /* Need 7 A4s for phase-coherent wrapping (7*10 = 70 ≡ 0 mod 14).
     * Space them evenly: width/7 = 280/7 = 40 cells apart.
     * Each A4: 5 boundary cells + 35 cells ether at new phase. */
    int a4b[] = {0, 1, 1, 1, 0};
    int phase = 0;
    int spacing = 42; /* 42 cells per A4 section (42%14=0) */
    for (int k = 0; k < 7; k++) {
        int pos = k * spacing;
        /* Find valid A4 position (pos%14 in {0,6,12}) */
        while ((pos + k * 0) % 14 != 0 && pos % 14 != 6 && pos % 14 != 12)
            pos++; /* shouldn't need adjustment if spacing is multiple of 14 */
        for (int j = 0; j < 5; j++)
            cells[pos + j] = a4b[j];
        phase += 10;
        /* Fill ether between this A4 and the next */
        int fill_start = pos + 5;
        int fill_end = (k < 6) ? (k + 1) * spacing : width;
        for (int j = fill_start; j < fill_end; j++)
            cells[j] = ETHER[((j - phase) % 14 + 14) % 14];
    }

    int *initial = malloc((size_t)width * sizeof(int));
    memcpy(initial, cells, (size_t)width * sizeof(int));

    Automaton *a = automaton_create_from_cells(cells, width);
    a->periodic = 1;

    /* Run for exactly one full wrap: 294 cells / (2/3) = 441 gen */
    for (int g = 0; g < 441; g++)
        automaton_step(a);

    int match = 1;
    for (int i = 0; i < width; i++) {
        if (a->cells[i] != initial[i]) {
            match = 0;
            break;
        }
    }

    tap_ok(match, "A4 stream on periodic tape returns after one wrap");

    /* Run 10 wraps */
    for (int g = 441; g < 4410; g++)
        automaton_step(a);

    match = 1;
    for (int i = 0; i < width; i++) {
        if (a->cells[i] != initial[i]) {
            match = 0;
            break;
        }
    }

    tap_ok(match, "A4 stream on periodic tape stable after 10 wraps");

    automaton_destroy(a);
    free(cells);
    free(initial);
}

int main(void) {
    tap_plan(6);

    test_periodic_ether();
    test_periodic_c2_stable();
    test_periodic_a4();

    return tap_finish();
}
