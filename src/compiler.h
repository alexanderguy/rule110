#ifndef COMPILER_H
#define COMPILER_H

#include "cyclic_tag.h"
#include "stack_lang.h"

typedef struct {
    int **productions;
    int *prod_lens;
    int num_productions;
    int alphabet_size;
    int *initial_word;
    int initial_word_len;
    int result_symbol;
    int halt_symbol;
    int padding_symbol;
} TagSystem;

typedef struct {
    CyclicTag *cts;
    int tag_alphabet_size;
    int tag_result_symbol;
    int tag_padding_symbol;
    int max_cts_steps;
} CompileResult;

TagSystem *compile_to_tag(Instruction *code, int code_len);
int tag_system_run(TagSystem *ts, int max_steps);
CompileResult *compile_to_cts(Instruction *code, int code_len);
int decode_cts_result(CompileResult *cr);
int cts_computation_done(CompileResult *cr);
void tag_system_destroy(TagSystem *ts);
void compile_result_destroy(CompileResult *cr);

#endif
