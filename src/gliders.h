#ifndef GLIDERS_H
#define GLIDERS_H

#include "cyclic_tag.h"

typedef struct {
    int *cells;
    int width;
    int num_cts_productions;
    int cts_data_len;
} R110Encoding;

/* Verified glider placement: fill a cell array with ether and place
 * C2 gliders at specified positions to encode CTS data bits.
 * Returns an R110Encoding with the initial condition. */
R110Encoding *encode_cts_to_r110(CyclicTag *cts);
void r110_encoding_destroy(R110Encoding *enc);

/* Place pure ether on a cell array */
void gliders_fill_ether(int *cells, int width);

/* Place a single C2 glider at position pos (accumulates phase offset).
 * Returns the new ether phase after this glider. */
int gliders_place_c2(int *cells, int width, int pos, int left_phase);

#endif
