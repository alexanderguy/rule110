#ifndef GLIDERS_H
#define GLIDERS_H

#include "cyclic_tag.h"

typedef struct {
    int *cells;
    int width;
    int num_cts_productions;
    int cts_data_len;
    int *c2_positions; /* absolute positions of each C2 on the tape */
    int num_c2;
} R110Encoding;

/* Verified glider placement: fill a cell array with ether and place
 * C2 gliders at specified positions to encode CTS data bits.
 * Returns an R110Encoding with the initial condition. */
R110Encoding *encode_cts_to_r110(CyclicTag *cts);
void r110_encoding_destroy(R110Encoding *enc);

/* Place pure ether on a cell array */
void gliders_fill_ether(int *cells, int width);

/* Decode an R110 encoding back to the computed result.
 * Uses stored C2 positions → spacings → CTS bits → tag symbols → count.
 * Returns the result (count of result symbols), or -1 on error. */
int decode_r110_encoding(R110Encoding *enc, int tag_alphabet_size,
                         int tag_result_symbol);

#endif
