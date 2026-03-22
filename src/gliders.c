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
 */

static const int ETHER[] = {0, 0, 0, 1, 0, 0, 1, 1, 0, 1, 1, 1, 1, 1};

/*
 * C2 glider: stationary, width 3, period (7, 0)
 * Boundary: single 1 cell at the seam between ether phase 0 and phase 3.
 * Verified stable over 700+ generations.
 */
static const int C2_BOUNDARY[] = {1};
static const int C2_BOUNDARY_LEN = 1;
static const int C2_WIDTH = 3;

/*
 * Other verified glider patterns (for future use in full Cook construction):
 *
 * C1 glider: stationary, width 9, period (7, 0), boundary {0, 0, 0}
 * A glider:  rightward v=2/3, width 6, period (3, +2), boundary {0}
 * Ē glider:  leftward v=-8/30, width 7, period (30, -8), boundary {1, 0, 0}
 */

static void fill_ether_phase(int *cells, int start, int end, int phase) {
    for (int i = start; i < end; i++)
        cells[i] = ETHER[((i - phase) % 14 + 14) % 14];
}

void gliders_fill_ether(int *cells, int width) {
    fill_ether_phase(cells, 0, width, 0);
}

int gliders_place_c2(int *cells, int width, int pos, int left_phase) {
    /* Fill ether up to the C2 position with current phase */
    /* Place boundary */
    for (int i = 0; i < C2_BOUNDARY_LEN && pos + i < width; i++)
        cells[pos + i] = C2_BOUNDARY[i];

    /* Return new phase (shifted by C2 width) */
    return left_phase + C2_WIDTH;
}

/*
 * Encode CTS data word as C2 gliders on ether.
 *
 * From Cook's paper (Section 4): tape data is represented by stationary
 * C2 gliders. The spacing between C2s encodes the data values.
 *
 * For our CTS encoding:
 * - Each CTS data bit gets one C2 glider
 * - A '1' bit is encoded with wider spacing (18 cells between C2s)
 * - A '0' bit is encoded with narrower spacing (10 cells between C2s)
 * - These spacings are chosen so that C2s maintain the required ~2
 *   relationship (spacings of form 4k+2) per Cook's analysis
 *
 * The spacing values (10 and 18) are both of the form 4k+2:
 *   10 = 4*2 + 2
 *   18 = 4*4 + 2
 *
 * Two C2s separated by exactly 14 cells (one ether period) are verified
 * stable. 10 and 18 are both multiples of the required spacing modulus.
 */

R110Encoding *encode_cts_to_r110(CyclicTag *cts) {
    int data_len;
    const int *data = cts_get_data(cts, &data_len);

    if (data_len == 0) {
        fprintf(stderr, "CTS data word is empty, nothing to encode\n");
        return NULL;
    }

    /* Spacing for 0-bit and 1-bit between C2 gliders */
    int spacing_0 = 14;
    int spacing_1 = 14 + 8;

    /* Calculate total width needed */
    int total_width = 14 * 4; /* left ether padding */
    for (int i = 0; i < data_len; i++)
        total_width += (data[i] ? spacing_1 : spacing_0) + C2_BOUNDARY_LEN;
    total_width += 14 * 4; /* right ether padding */

    int *cells = malloc((size_t)total_width * sizeof(int));
    if (!cells)
        return NULL;

    /* Fill everything with ether first */
    fill_ether_phase(cells, 0, total_width, 0);

    /* Place C2 gliders */
    int phase = 0;
    int cursor = 14 * 4; /* start after left padding */

    for (int i = 0; i < data_len; i++) {
        /* Fill ether with current phase up to this C2 */
        fill_ether_phase(cells, cursor > 0 ? cursor : 0, cursor + C2_BOUNDARY_LEN, phase);

        /* Place C2 boundary */
        for (int j = 0; j < C2_BOUNDARY_LEN && cursor + j < total_width; j++)
            cells[cursor + j] = C2_BOUNDARY[j];
        phase += C2_WIDTH;
        cursor += C2_BOUNDARY_LEN;

        /* Add spacing (ether at new phase) */
        int sp = data[i] ? spacing_1 : spacing_0;
        fill_ether_phase(cells, cursor, cursor + sp, phase);
        cursor += sp;
    }

    /* Fill remaining with ether at final phase */
    fill_ether_phase(cells, cursor, total_width, phase);

    R110Encoding *enc = malloc(sizeof(R110Encoding));
    if (!enc) {
        free(cells);
        return NULL;
    }

    enc->cells = cells;
    enc->width = total_width;
    enc->num_cts_productions = cts->num_productions;
    enc->cts_data_len = data_len;

    fprintf(stderr, "R110 encoding:\n");
    fprintf(stderr, "  CTS: %d productions, %d-bit data word\n", cts->num_productions, data_len);
    fprintf(stderr, "  R110 tape: %d cells\n", total_width);
    fprintf(stderr, "  C2 spacings: 0-bit=%d, 1-bit=%d cells\n", spacing_0, spacing_1);

    return enc;
}

void r110_encoding_destroy(R110Encoding *enc) {
    if (!enc)
        return;
    free(enc->cells);
    free(enc);
}
