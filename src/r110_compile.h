#ifndef R110_COMPILE_H
#define R110_COMPILE_H

#include "stack_lang.h"

/*
 * Compile a stack program to a Rule 110 initial condition.
 *
 * Uses Cook's CTToR110 construction: stack program -> 2-tag system
 * -> CTS (1-hot, padded to mult of 6) -> R110 initial condition.
 *
 * Returns a heap-allocated cell array, or NULL on error.
 * Caller must free the returned array.
 */
int *compile_program_to_r110(Instruction *code, int code_len, int *out_width);

#endif
