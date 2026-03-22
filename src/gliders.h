#ifndef GLIDERS_H
#define GLIDERS_H

#include "cyclic_tag.h"

typedef struct {
    int *cells;
    int width;
    int num_cts_productions;
    int cts_data_len;
} R110Encoding;

R110Encoding *encode_cts_to_r110(CyclicTag *cts);
void r110_encoding_destroy(R110Encoding *enc);

#endif
