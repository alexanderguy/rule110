#include "gliders.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Rule 110 Glider Catalog
 *
 * All gliders exist on the period-14 ether background.
 * Each glider is defined by:
 *   - Its "width" (mod 14): the phase offset between left and right ether
 *   - Its boundary pattern: the cells at the seam between the two ether phases
 *   - Its period: (time steps, spatial displacement) for one cycle
 *
 * Patterns verified experimentally against our Rule 110 simulator.
 *
 * Other verified glider patterns (for future use in full Cook construction):
 *   C1 glider: stationary, width 9, period (7, 0), boundary {0, 0, 0}
 *   A glider:  rightward v=2/3, width 6, period (3, +2), boundary {0}
 *   A4 glider: rightward v=2/3, width 10, period (3, +2), boundary {0,1,1,1,0}
 *   Ē glider:  leftward v=-8/30, width 7, period (30, -8), boundary {1, 0, 0}
 */

static const int ETHER[] = {0, 0, 0, 1, 0, 0, 1, 1, 0, 1, 1, 1, 1, 1};
static const int C2_WIDTH = 3;

static void fill_ether_phase(int *cells, int start, int end, int phase) {
    for (int i = start; i < end; i++)
        cells[i] = ETHER[((i - phase) % 14 + 14) % 14];
}

void gliders_fill_ether(int *cells, int width) {
    fill_ether_phase(cells, 0, width, 0);
}

/*
 * C2 glider boundary lookup table.
 *
 * A C2 is a single-cell boundary between ether at left_phase and
 * ether at left_phase+3. The boundary value (0 or 1) and the valid
 * position within the ether period depend on the left_phase.
 *
 * For each left_phase (0..13), there are 5 valid (pos%14, boundary_value)
 * pairs. We store the first one found for each left_phase.
 *
 * Discovered by exhaustive search: for every left_phase, try all 14
 * positions and both boundary values, verify period-7 stability.
 *
 * The table stores: for left_phase P, the first valid position offset
 * (relative to ether period) and the boundary cell value.
 */
static const struct {
    int pos_offset; /* position within ether period (pos % 14) */
    int boundary;   /* cell value at the boundary */
} C2_LOOKUP[14] = {
    {0, 1},  /* left_phase= 0 */
    {1, 1},  /* left_phase= 1 */
    {2, 1},  /* left_phase= 2 */
    {0, 1},  /* left_phase= 3 */
    {1, 1},  /* left_phase= 4 */
    {2, 1},  /* left_phase= 5 */
    {3, 1},  /* left_phase= 6 */
    {4, 1},  /* left_phase= 7 */
    {0, 0},  /* left_phase= 8 */
    {1, 0},  /* left_phase= 9 */
    {2, 0},  /* left_phase=10 */
    {0, 0},  /* left_phase=11 */
    {0, 0},  /* left_phase=12 */
    {1, 0},  /* left_phase=13 */
};

/*
 * Place a C2 glider at the next valid position starting from cursor.
 * Fills ether up to the boundary, places the boundary cell, and
 * advances cursor and phase.
 * Returns the position where the C2 was placed.
 */
static int place_c2(int *cells, int *cursor, int *phase, int max_width) {
    int lp = ((*phase) % 14 + 14) % 14;
    int target_offset = C2_LOOKUP[lp].pos_offset;
    int bnd_val = C2_LOOKUP[lp].boundary;

    /* Advance cursor to the next position matching target_offset */
    while ((*cursor % 14 + 14) % 14 != target_offset) {
        if (*cursor < max_width)
            cells[*cursor] = ETHER[((*cursor - *phase) % 14 + 14) % 14];
        (*cursor)++;
    }

    int pos = *cursor;
    if (pos < max_width)
        cells[pos] = bnd_val;
    *phase += C2_WIDTH;
    (*cursor)++;
    return pos;
}

/*
 * Encode CTS data word as C2 gliders on ether.
 *
 * Each CTS data bit becomes one C2 glider. The spacing between C2s
 * encodes the data values:
 *   0-bit: 16 cells between C2 boundaries
 *   1-bit: 30 cells between C2 boundaries
 *
 * Both spacings are "universal" -- they work for ANY starting position
 * at ANY ether phase, satisfying Cook's C2^(4k+2)C2 requirement.
 * Universal spacings follow the pattern 14k+2 (2, 16, 30, 44, ...).
 *
 * C2 boundaries are phase-aware: the boundary cell value and position
 * are looked up from a table indexed by the current ether phase.
 */

R110Encoding *encode_cts_to_r110(CyclicTag *cts) {
    int data_len;
    const int *data = cts_get_data(cts, &data_len);

    if (data_len == 0) {
        fprintf(stderr, "CTS data word is empty, nothing to encode\n");
        return NULL;
    }

    int spacing_0 = 16;
    int spacing_1 = 30;

    /* Calculate total width needed (generous upper bound) */
    int total_width = 14 * 4;
    for (int i = 0; i < data_len; i++)
        total_width += (data[i] ? spacing_1 : spacing_0) + 1 + 14;
    total_width += 14 * 4;

    int *cells = malloc((size_t)total_width * sizeof(int));
    int *c2_pos = malloc((size_t)data_len * sizeof(int));
    if (!cells || !c2_pos) {
        free(cells);
        free(c2_pos);
        return NULL;
    }

    /* Left padding: ether at phase 0 */
    int phase = 0;
    int cursor = 0;
    fill_ether_phase(cells, 0, 14 * 4, 0);
    cursor = 14 * 4;

    for (int i = 0; i < data_len; i++) {
        c2_pos[i] = place_c2(cells, &cursor, &phase, total_width);

        /* Fill spacing with ether at new phase */
        int sp = data[i] ? spacing_1 : spacing_0;
        if (cursor + sp <= total_width)
            fill_ether_phase(cells, cursor, cursor + sp, phase);
        cursor += sp;
    }

    /* Fill remaining with ether at final phase */
    if (cursor < total_width)
        fill_ether_phase(cells, cursor, total_width, phase);

    /* Trim to actual used width */
    int actual_width = cursor + 14 * 4;
    if (actual_width > total_width)
        actual_width = total_width;

    R110Encoding *enc = malloc(sizeof(R110Encoding));
    if (!enc) {
        free(cells);
        return NULL;
    }

    enc->cells = cells;
    enc->width = actual_width;
    enc->num_cts_productions = cts->num_productions;
    enc->cts_data_len = data_len;
    enc->c2_positions = c2_pos;
    enc->num_c2 = data_len;

    fprintf(stderr, "R110 encoding:\n");
    fprintf(stderr, "  CTS: %d productions, %d-bit data word\n",
            cts->num_productions, data_len);
    fprintf(stderr, "  R110 tape: %d cells (%d per 0-bit, %d per 1-bit)\n",
            actual_width, spacing_0, spacing_1);

    return enc;
}

void r110_encoding_destroy(R110Encoding *enc) {
    if (!enc)
        return;
    free(enc->cells);
    free(enc->c2_positions);
    free(enc);
}

static int decode_from_positions(const int *c2_pos, int num_c2,
                                  int *bits, int max_bits) {
    if (num_c2 < 2)
        return 0;

    int bit_count = 0;
    for (int i = 0; i < num_c2 - 1 && bit_count < max_bits; i++) {
        int spacing = c2_pos[i + 1] - c2_pos[i];
        /* The encoder fills 16 or 30 cells of ether between C2s,
         * plus alignment adds 0-13 extra cells, plus 1 for the boundary.
         * So 0-bit spacings are 17-30, 1-bit spacings are 31-44.
         * These ranges don't overlap; threshold at 31. */
        bits[bit_count++] = (spacing >= 31) ? 1 : 0;
    }

    return bit_count;
}

/*
 * Steps 3-5: Decode CTS bits back through 1-hot encoding to tag symbols,
 * then count result symbols to get the computed answer.
 *
 * The CTS encodes tag symbols using 1-hot: each tag symbol i is an
 * N-bit string where only bit i is set (N = tag alphabet size).
 * We chunk the decoded bits into groups of N, find the set bit in
 * each chunk, and count how many are the result symbol.
 */
/*
 * Decode an R110 encoding back to the computed result.
 *
 * Pipeline: stored C2 positions → spacings → CTS data bits →
 * reverse 1-hot encoding → tag symbols → count result symbols.
 */
int decode_r110_encoding(R110Encoding *enc, int tag_alphabet_size,
                         int tag_result_symbol) {
    if (!enc || enc->num_c2 < 2 || tag_alphabet_size <= 0)
        return -1;

    /* Step 1-2: decode C2 spacings to CTS data bits */
    int bits[4096];
    int num_bits = decode_from_positions(enc->c2_positions, enc->num_c2,
                                         bits, 4096);
    if (num_bits == 0)
        return -1;

    /* Step 3-4: reverse the 1-hot encoding.
     * Each tag symbol was encoded as an N-bit 1-hot string.
     * Chunk the bits into groups of N, find the set bit in each. */
    int n = tag_alphabet_size;
    int result_count = 0;
    int full_chunks = num_bits / n;

    for (int i = 0; i < full_chunks; i++) {
        const int *chunk = bits + i * n;
        /* Step 5: count result symbols */
        if (chunk[tag_result_symbol] == 1)
            result_count++;
    }

    return result_count;
}
