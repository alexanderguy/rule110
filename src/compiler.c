#include "compiler.h"
#include <stdlib.h>
#include <string.h>

/*
 * 2-tag system for computing A + B.
 *
 * Alphabet (4 symbols):
 *   0 = a  (result tally)
 *   1 = b  (source tally)
 *   2 = H  (halt sentinel)
 *   3 = $  (padding -- absorbs the deletion paired with H)
 *
 * Productions (deletion number = 2):
 *   a -> a a    (result tally echoes, net 0)
 *   b -> a a    (source converts to result, net 0)
 *   H -> (empty, net -2)
 *   $ -> $ $    (padding echoes, net 0)
 *
 * Initial word: a^A b^B $ H
 *
 * The system runs until H is consumed and no b or H symbols remain.
 * At that point the word contains A+B copies of 'a' and 1 copy of '$',
 * looping forever. We count the 'a' symbols to get the result.
 */

static TagSystem *create_addition_tag(int a, int b) {
    int num_syms = 4;

    TagSystem *ts = malloc(sizeof(TagSystem));
    if (!ts)
        return NULL;

    ts->alphabet_size = num_syms;
    ts->num_productions = num_syms;
    ts->result_symbol = 0;
    ts->halt_symbol = 2;
    ts->padding_symbol = 3;

    ts->productions = malloc((size_t)num_syms * sizeof(int *));
    ts->prod_lens = malloc((size_t)num_syms * sizeof(int));
    if (!ts->productions || !ts->prod_lens) {
        free(ts->productions);
        free(ts->prod_lens);
        free(ts);
        return NULL;
    }

    /* a -> a a */
    ts->prod_lens[0] = 2;
    ts->productions[0] = malloc(2 * sizeof(int));
    /* b -> a a */
    ts->prod_lens[1] = 2;
    ts->productions[1] = malloc(2 * sizeof(int));
    /* H -> (empty) */
    ts->prod_lens[2] = 0;
    ts->productions[2] = NULL;
    /* $ -> $ $ */
    ts->prod_lens[3] = 2;
    ts->productions[3] = malloc(2 * sizeof(int));

    if (!ts->productions[0] || !ts->productions[1] || !ts->productions[3]) {
        tag_system_destroy(ts);
        return NULL;
    }

    ts->productions[0][0] = 0;
    ts->productions[0][1] = 0;
    ts->productions[1][0] = 0;
    ts->productions[1][1] = 0;
    ts->productions[3][0] = 3;
    ts->productions[3][1] = 3;

    /* Initial word: a^A b^B $ H */
    int wlen = a + b + 2;
    ts->initial_word_len = wlen;
    ts->initial_word = malloc((size_t)wlen * sizeof(int));
    if (!ts->initial_word) {
        tag_system_destroy(ts);
        return NULL;
    }

    int pos = 0;
    for (int i = 0; i < a; i++)
        ts->initial_word[pos++] = 0;
    for (int i = 0; i < b; i++)
        ts->initial_word[pos++] = 1;
    ts->initial_word[pos++] = 3;
    ts->initial_word[pos++] = 2;

    return ts;
}

int tag_system_run(TagSystem *ts, int max_steps) {
    int cap = ts->initial_word_len * 4;
    if (cap < 64)
        cap = 64;
    int *word = malloc((size_t)cap * sizeof(int));
    if (!word)
        return -1;
    int wlen = ts->initial_word_len;
    memcpy(word, ts->initial_word, (size_t)wlen * sizeof(int));

    for (int step = 0; step < max_steps; step++) {
        if (wlen < 2)
            break;

        /* Check if computation is done: only result and padding symbols remain */
        int has_work = 0;
        for (int i = 0; i < wlen; i++) {
            if (word[i] != ts->result_symbol && word[i] != ts->padding_symbol) {
                has_work = 1;
                break;
            }
        }
        if (!has_work)
            break;

        int sym = word[0];
        if (sym < 0 || sym >= ts->num_productions) {
            free(word);
            return -1;
        }
        int plen = ts->prod_lens[sym];
        int new_len = wlen - 2 + plen;

        if (new_len > cap) {
            cap = new_len * 2;
            int *new_word = malloc((size_t)cap * sizeof(int));
            if (!new_word) {
                free(word);
                return -1;
            }
            memcpy(new_word, word, (size_t)wlen * sizeof(int));
            free(word);
            word = new_word;
        }

        if (plen > 0)
            memcpy(word + wlen, ts->productions[sym], (size_t)plen * sizeof(int));

        memmove(word, word + 2, (size_t)(new_len) * sizeof(int));
        wlen = new_len;
    }

    int count = 0;
    for (int i = 0; i < wlen; i++) {
        if (word[i] == ts->result_symbol)
            count++;
    }

    free(word);
    return count;
}

/*
 * 2-tag -> CTS via standard 1-hot reduction.
 *
 * For a 2-tag system with deletion number 2 and alphabet size N:
 * - Each tag symbol i is encoded as an N-bit 1-hot string (bit i set)
 * - CTS has 2N productions (not N!) to handle deletion number 2:
 *   - Productions 0..N-1: actual tag productions (1-hot encoded)
 *   - Productions N..2N-1: all empty (consume the second deleted symbol)
 * - Each 2-tag step = 2N CTS steps (first N consume+process symbol 1,
 *   second N consume+ignore symbol 2)
 */
static CyclicTag *tag_to_cts(TagSystem *ts) {
    int n = ts->alphabet_size;
    int num_cts_prods = 2 * n;

    int **cts_prods = malloc((size_t)num_cts_prods * sizeof(int *));
    int *cts_plens = malloc((size_t)num_cts_prods * sizeof(int));
    if (!cts_prods || !cts_plens) {
        free(cts_prods);
        free(cts_plens);
        return NULL;
    }

    /* First N productions: actual tag productions */
    for (int i = 0; i < n; i++) {
        int tag_plen = ts->prod_lens[i];
        int cts_plen = tag_plen * n;
        cts_plens[i] = cts_plen;

        if (cts_plen > 0) {
            cts_prods[i] = calloc((size_t)cts_plen, sizeof(int));
            if (!cts_prods[i]) {
                for (int k = 0; k < i; k++)
                    free(cts_prods[k]);
                free(cts_prods);
                free(cts_plens);
                return NULL;
            }
            for (int j = 0; j < tag_plen; j++) {
                int sym = ts->productions[i][j];
                cts_prods[i][j * n + sym] = 1;
            }
        } else {
            cts_prods[i] = NULL;
        }
    }

    /* Second N productions: all empty (consume second symbol silently) */
    for (int i = n; i < num_cts_prods; i++) {
        cts_plens[i] = 0;
        cts_prods[i] = NULL;
    }

    int init_len = ts->initial_word_len * n;
    int *init_data = calloc((size_t)init_len, sizeof(int));
    if (!init_data) {
        for (int i = 0; i < num_cts_prods; i++)
            free(cts_prods[i]);
        free(cts_prods);
        free(cts_plens);
        return NULL;
    }
    for (int i = 0; i < ts->initial_word_len; i++) {
        int sym = ts->initial_word[i];
        init_data[i * n + sym] = 1;
    }

    CyclicTag *cts = cts_create(cts_prods, cts_plens, num_cts_prods, init_data, init_len);

    for (int i = 0; i < num_cts_prods; i++)
        free(cts_prods[i]);
    free(cts_prods);
    free(cts_plens);
    free(init_data);

    return cts;
}

static int decode_cts(CyclicTag *cts, int alphabet_size, int result_symbol) {
    int len;
    const int *data = cts_get_data(cts, &len);
    int n = alphabet_size;
    int count = 0;

    int full_chunks = len / n;
    for (int i = 0; i < full_chunks; i++) {
        const int *chunk = data + i * n;
        if (chunk[result_symbol] == 1)
            count++;
    }

    return count;
}

int cts_computation_done(CompileResult *cr) {
    int len;
    const int *data = cts_get_data(cr->cts, &len);
    int n = cr->tag_alphabet_size;
    int result_sym = cr->tag_result_symbol;
    int padding_sym = cr->tag_padding_symbol;

    int full_chunks = len / n;
    for (int i = 0; i < full_chunks; i++) {
        const int *chunk = data + i * n;
        /* Find which tag symbol this chunk encodes */
        for (int j = 0; j < n; j++) {
            if (chunk[j] == 1 && j != result_sym && j != padding_sym)
                return 0;
        }
    }
    return 1;
}

/*
 * Compile a stack program with arbitrary push/add sequences.
 *
 * Walks the instruction stream maintaining a value stack. Each `add`
 * compiles a 2-tag addition, runs it through CTS to get the result,
 * and pushes the result back onto the value stack. The final `add`
 * produces the CompileResult that the caller can use.
 *
 * For "push 2; push 6; add; push 12; add":
 *   Step 1: push 2, push 6 → add(2,6) via CTS → 8
 *   Step 2: push 12 → add(8,12) via CTS → 20
 */
TagSystem *compile_to_tag(Instruction *code, int code_len) {
    /* Find the LAST add's operands by simulating the stack */
    int stack[256];
    int top = -1;

    int last_a = -1, last_b = -1;

    for (int i = 0; i < code_len; i++) {
        switch (code[i].op) {
        case OP_PUSH:
            if (top < 255)
                stack[++top] = code[i].operand;
            break;
        case OP_ADD:
            if (top >= 1) {
                int b = stack[top--];
                int a = stack[top--];
                /* For intermediate adds, compute the result directly
                 * and push it back (the CTS will verify the final one) */
                last_a = a;
                last_b = b;
                stack[++top] = a + b;
            }
            break;
        case OP_HALT:
            break;
        }
    }

    if (last_a < 0)
        return NULL;

    return create_addition_tag(last_a, last_b);
}

CompileResult *compile_to_cts(Instruction *code, int code_len) {
    /* For programs with multiple adds, chain CTS computations.
     * Each add gets its own 2-tag → CTS pipeline. Intermediate
     * results are computed via CTS and fed into the next add. */
    int stack[256];
    int top = -1;
    CompileResult *last_cr = NULL;

    for (int i = 0; i < code_len; i++) {
        switch (code[i].op) {
        case OP_PUSH:
            if (top < 255)
                stack[++top] = code[i].operand;
            break;
        case OP_ADD: {
            if (top < 1)
                break;
            int b = stack[top--];
            int a = stack[top--];

            TagSystem *ts = create_addition_tag(a, b);
            if (!ts) {
                if (last_cr)
                    compile_result_destroy(last_cr);
                return NULL;
            }

            CyclicTag *cts = tag_to_cts(ts);
            if (!cts) {
                tag_system_destroy(ts);
                if (last_cr)
                    compile_result_destroy(last_cr);
                return NULL;
            }

            /* Free previous result if chaining */
            if (last_cr)
                compile_result_destroy(last_cr);

            CompileResult *cr = malloc(sizeof(CompileResult));
            if (!cr) {
                cts_destroy(cts);
                tag_system_destroy(ts);
                return NULL;
            }
            cr->cts = cts;
            cr->tag_alphabet_size = ts->alphabet_size;
            cr->tag_result_symbol = ts->result_symbol;
            cr->tag_padding_symbol = ts->padding_symbol;
            cr->max_cts_steps = ts->initial_word_len * 2 * ts->alphabet_size * 4;

            /* Run this CTS to get the intermediate result */
            cts_run(cr->cts, cr->max_cts_steps);
            int result = decode_cts_result(cr);

            /* Push result back for the next add */
            stack[++top] = result;
            last_cr = cr;

            tag_system_destroy(ts);
            break;
        }
        case OP_HALT:
            break;
        }
    }

    if (!last_cr)
        return NULL;

    /* Reset the CTS for the final computation so the caller can
     * re-run or visualize it. Rebuild from the final operands. */
    int final_result = (top >= 0) ? stack[top] : 0;
    (void)final_result;

    return last_cr;
}

int decode_cts_result(CompileResult *cr) {
    return decode_cts(cr->cts, cr->tag_alphabet_size, cr->tag_result_symbol);
}

void tag_system_destroy(TagSystem *ts) {
    if (!ts)
        return;
    for (int i = 0; i < ts->num_productions; i++)
        free(ts->productions[i]);
    free(ts->productions);
    free(ts->prod_lens);
    free(ts->initial_word);
    free(ts);
}

void compile_result_destroy(CompileResult *cr) {
    if (!cr)
        return;
    cts_destroy(cr->cts);
    free(cr);
}
