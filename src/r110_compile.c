#include "r110_compile.h"
#include "r110_constants.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Cook's CTToR110 compiler, ported to C.
 *
 * Pre-computed glider structures (S1-S5) and component configs (C1-C5)
 * are in r110_constants.h, generated from the Python translation of
 * Cook's Mathematica code.
 */

/* ---- Dynamic bit array ---- */

typedef struct {
    int *data;
    int len;
    int cap;
} BitArray;

static BitArray ba_create(int initial_cap) {
    BitArray ba;
    ba.cap = initial_cap < 256 ? 256 : initial_cap;
    ba.data = malloc((size_t)ba.cap * sizeof(int));
    ba.len = 0;
    return ba;
}

static int ba_grow(BitArray *ba, int needed) {
    while (ba->len + needed > ba->cap)
        ba->cap *= 2;
    int *tmp = realloc(ba->data, (size_t)ba->cap * sizeof(int));
    if (!tmp)
        return -1;
    ba->data = tmp;
    return 0;
}

static int ba_extend(BitArray *ba, const int *vals, int n) {
    if (n <= 0)
        return 0;
    if (ba_grow(ba, n) < 0)
        return -1;
    memcpy(ba->data + ba->len, vals, (size_t)n * sizeof(int));
    ba->len += n;
    return 0;
}

static int ba_extend_bg(BitArray *ba, int start, int n) {
    if (n <= 0)
        return 0;
    if (ba_grow(ba, n) < 0)
        return -1;
    for (int i = 0; i < n; i++)
        ba->data[ba->len++] = R110_BGI[((start - 1 + i) % 14 + 14) % 14];
    return 0;
}

/* ---- Struct accessor ---- */

typedef struct {
    const int *x;
    const int *y;
    const int *pl;
    const int *pr;
    const int *bits;
    const int *boff;
    const int *blen;
    int count;
} StructDef;

static StructDef get_struct(int idx) {
    StructDef sd;
    switch (idx) {
    case 1:
        sd.x = R110_S1_X; sd.y = R110_S1_Y; sd.pl = R110_S1_PL;
        sd.pr = R110_S1_PR; sd.bits = R110_S1_BITS;
        sd.boff = R110_S1_BOFF; sd.blen = R110_S1_BLEN;
        sd.count = R110_S1_COUNT; break;
    case 2:
        sd.x = R110_S2_X; sd.y = R110_S2_Y; sd.pl = R110_S2_PL;
        sd.pr = R110_S2_PR; sd.bits = R110_S2_BITS;
        sd.boff = R110_S2_BOFF; sd.blen = R110_S2_BLEN;
        sd.count = R110_S2_COUNT; break;
    case 3:
        sd.x = R110_S3_X; sd.y = R110_S3_Y; sd.pl = R110_S3_PL;
        sd.pr = R110_S3_PR; sd.bits = R110_S3_BITS;
        sd.boff = R110_S3_BOFF; sd.blen = R110_S3_BLEN;
        sd.count = R110_S3_COUNT; break;
    case 4:
        sd.x = R110_S4_X; sd.y = R110_S4_Y; sd.pl = R110_S4_PL;
        sd.pr = R110_S4_PR; sd.bits = R110_S4_BITS;
        sd.boff = R110_S4_BOFF; sd.blen = R110_S4_BLEN;
        sd.count = R110_S4_COUNT; break;
    case 5:
        sd.x = R110_S5_X; sd.y = R110_S5_Y; sd.pl = R110_S5_PL;
        sd.pr = R110_S5_PR; sd.bits = R110_S5_BITS;
        sd.boff = R110_S5_BOFF; sd.blen = R110_S5_BLEN;
        sd.count = R110_S5_COUNT; break;
    default:
        memset(&sd, 0, sizeof(sd)); break;
    }
    return sd;
}

static const int *get_c(int idx, int *out_len) {
    switch (idx) {
    case 1: *out_len = R110_C1_LEN; return R110_C1;
    case 2: *out_len = R110_C2_LEN; return R110_C2;
    case 3: *out_len = R110_C3_LEN; return R110_C3;
    case 4: *out_len = R110_C4_LEN; return R110_C4;
    case 5: *out_len = R110_C5_LEN; return R110_C5;
    default: *out_len = 0; return NULL;
    }
}

/* ---- sadd: join a structure block onto running bit array ---- */

typedef struct {
    int x, y;
} Pos;

static Pos sadd(Pos cur, BitArray *bits, int dx, int dy, StructDef sd,
                int *err) {
    int x1 = dx - cur.x;
    int y1 = dy - cur.y;

    while (y1 > 0) {
        if (sd.count > 30) {
            x1 += 8;
            y1 -= 30;
        } else {
            x1 -= 2;
            y1 -= 3;
        }
    }

    int target_y = -y1;
    for (int i = 0; i < sd.count; i++) {
        if (sd.y[i] == target_y) {
            int sx = sd.x[i];
            int spl = sd.pl[i];
            int sb_off = sd.boff[i];
            int sb_len = sd.blen[i];

            int pad_len = x1 + sx;
            if (pad_len > 0)
                ba_extend_bg(bits, spl - x1 - sx, pad_len);
            ba_extend(bits, sd.bits + sb_off, sb_len);

            Pos result;
            result.x = sx + sb_len;
            result.y = target_y;
            return result;
        }
    }

    fprintf(stderr, "r110_compile: sadd failed to find y=%d\n", target_y);
    *err = 1;
    return cur;
}

/* ---- Block spec: (dx, dy, struct_index) ---- */

typedef struct {
    int dx, dy;
    int struct_idx; /* 1-5, indexes into S[] */
} BlockSpec;

/* ---- Main compiler ---- */

/*
 * Build CTS rules and initial word from a stack program's addition.
 *
 * For add(a, b): 2-tag system with alphabet {a,b,H,$} padded to 6,
 * 1-hot encoded to CTS with 12 productions.
 *
 * rules[i] = production for tag symbol i, 1-hot encoded, length mult of 6.
 * init = initial word, 1-hot encoded.
 */
static void build_cts_for_add(int a_val, int b_val,
                               int ***out_rules, int **out_rule_lens,
                               int *out_num_rules,
                               int **out_init, int *out_init_len) {
    /* Tag alphabet: {a=0, b=1, H=2, $=3, d4=4, d5=5} (padded to 6) */
    int n = 6; /* 1-hot width */
    int num_rules = 12; /* 2 * 6 (deletion number 2) */

    int **rules = calloc((size_t)num_rules, sizeof(int *));
    int *rlens = calloc((size_t)num_rules, sizeof(int));

    /* P0: a -> aa = [1,0,0,0,0,0,1,0,0,0,0,0] (12 bits) */
    rlens[0] = 12;
    rules[0] = calloc(12, sizeof(int));
    rules[0][0] = 1;
    rules[0][6] = 1;

    /* P1: b -> aa = [1,0,0,0,0,0,1,0,0,0,0,0] (12 bits) */
    rlens[1] = 12;
    rules[1] = calloc(12, sizeof(int));
    rules[1][0] = 1;
    rules[1][6] = 1;

    /* P2: H -> empty */
    rlens[2] = 0;
    rules[2] = NULL;

    /* P3: $ -> $$ = [0,0,0,1,0,0,0,0,0,1,0,0] (12 bits) */
    rlens[3] = 12;
    rules[3] = calloc(12, sizeof(int));
    rules[3][3] = 1;
    rules[3][9] = 1;

    /* P4-P11: empty (dummy + deletion padding) */
    for (int i = 4; i < num_rules; i++) {
        rlens[i] = 0;
        rules[i] = NULL;
    }

    /* Initial word: a^a_val b^b_val $ H (1-hot encoded) */
    int num_syms = a_val + b_val + 2;
    int init_len = num_syms * n;
    int *init = calloc((size_t)init_len, sizeof(int));

    int pos = 0;
    for (int i = 0; i < a_val; i++) {
        init[pos] = 1; /* a = 100000 */
        pos += n;
    }
    for (int i = 0; i < b_val; i++) {
        init[pos + 1] = 1; /* b = 010000 */
        pos += n;
    }
    init[pos + 3] = 1; /* $ = 000100 */
    pos += n;
    init[pos + 2] = 1; /* H = 001000 */

    *out_rules = rules;
    *out_rule_lens = rlens;
    *out_num_rules = num_rules;
    *out_init = init;
    *out_init_len = init_len;
}

static int *cts_to_r110(int **rules, int *rule_lens, int num_rules,
                         int *init, int init_len, int *out_width) {
    /* Step 1: Build g1 - list of block specs */
    int g1_cap = 256, g1_len = 0;
    BlockSpec *g1 = malloc((size_t)g1_cap * sizeof(BlockSpec));

    for (int ri = 0; ri < num_rules; ri++) {
        int rlen = rule_lens[ri];

        /* Build flat list of component indices for this rule.
         * Empty rule -> {2}
         * Non-empty -> {1, 3, 5-bit0} then {4, 5-bit_i} for each subsequent bit.
         * Max indices per rule: 3 + 2*(rlen-1) = 2*rlen+1 */
        int comp_cap = rlen > 0 ? 2 * rlen + 1 : 1;
        int *comp_idx = malloc((size_t)comp_cap * sizeof(int));
        int comp_len = 0;

        if (rlen == 0) {
            comp_idx[comp_len++] = 2;
        } else {
            comp_idx[comp_len++] = 1;
            comp_idx[comp_len++] = 3;
            comp_idx[comp_len++] = 5 - rules[ri][0];
            for (int bi = 1; bi < rlen; bi++) {
                comp_idx[comp_len++] = 4;
                comp_idx[comp_len++] = 5 - rules[ri][bi];
            }
        }

        /* Expand each component index a -> partition(C[a], 3) -> block specs */
        for (int ci = 0; ci < comp_len; ci++) {
            int a = comp_idx[ci];
            int c_len;
            const int *c = get_c(a, &c_len);
            if (!c)
                continue;

            for (int ti = 0; ti < c_len; ti += 3) {
                if (g1_len >= g1_cap) {
                    g1_cap *= 2;
                    BlockSpec *tmp = realloc(g1, (size_t)g1_cap * sizeof(BlockSpec));
                    if (!tmp) { free(comp_idx); free(g1); *out_width = 0; return NULL; }
                    g1 = tmp;
                }
                g1[g1_len].dx = c[ti];
                g1[g1_len].dy = c[ti + 1];
                g1[g1_len].struct_idx = c[ti + 2];
                g1_len++;
            }
        }
        free(comp_idx);
    }

    /* Step 2: MapThread optimization */
    BlockSpec *g1_copy = malloc((size_t)g1_len * sizeof(BlockSpec));
    memcpy(g1_copy, g1, (size_t)g1_len * sizeof(BlockSpec));

    for (int i = 0; i < g1_len; i++) {
        int ri = ((i - 6) % g1_len + g1_len) % g1_len;
        if (g1_copy[i].dx == 22 && g1_copy[i].dy == 11 &&
            g1_copy[i].struct_idx == 3 &&
            g1_copy[ri].dx == 22 && g1_copy[ri].dy == 11 &&
            g1_copy[ri].struct_idx == 3) {
            g1[i].dx = 20;
            g1[i].dy = 8;
        }
    }
    free(g1_copy);

    /* Save g1_orig */
    BlockSpec *g1_orig = malloc((size_t)g1_len * sizeof(BlockSpec));
    int g1_orig_len = g1_len;
    memcpy(g1_orig, g1, (size_t)g1_len * sizeof(BlockSpec));

    /* Step 3: Repeat until sum of dy divisible by 30 */
    int nr = 0;
    int g2_cap = g1_len * 4;
    BlockSpec *g2 = malloc((size_t)g2_cap * sizeof(BlockSpec));
    int g2_len = g1_len;
    memcpy(g2, g1, (size_t)g1_len * sizeof(BlockSpec));

    for (;;) {
        int dy_sum = 0;
        for (int i = 0; i < g2_len; i++)
            dy_sum += g2[i].dy;
        if (dy_sum % 30 == 0)
            break;
        nr++;
        while (g2_len + g1_orig_len > g2_cap) {
            g2_cap *= 2;
            g2 = realloc(g2, (size_t)g2_cap * sizeof(BlockSpec));
        }
        memcpy(g2 + g2_len, g1_orig, (size_t)g1_orig_len * sizeof(BlockSpec));
        g2_len += g1_orig_len;
    }

    /* Step 4: y1 */
    int y1 = g2[0].dy - 11;
    if (y1 < 0)
        y1 += 30;

    /* Step 5: x1 from last struct's snapshot with y == y1 */
    StructDef last_sd = get_struct(g2[g2_len - 1].struct_idx);
    int x1 = 0;
    for (int i = 0; i < last_sd.count; i++) {
        if (last_sd.y[i] == y1) {
            x1 = last_sd.x[i] + last_sd.blen[i];
            break;
        }
    }

    /* Step 6: Fold sadd over g2 to build b3 */
    int sadd_err = 0;
    BitArray b3 = ba_create(g2_len * 100);
    Pos cur = {x1, y1};
    for (int i = 0; i < g2_len && !sadd_err; i++) {
        StructDef sd = get_struct(g2[i].struct_idx);
        cur = sadd(cur, &b3, g2[i].dx, g2[i].dy, sd, &sadd_err);
    }
    if (sadd_err) {
        free(g1); free(g1_orig); free(g2); free(b3.data);
        *out_width = 0;
        return NULL;
    }
    Pos g3_pos = cur;

    /* Step 7: sp */
    if (nr == 0) {
        fprintf(stderr, "r110_compile: nr=0, cannot compute spacing\n");
        free(g1); free(g1_orig); free(g2);
        free(b3.data);
        return NULL;
    }
    int sp = (5 * b3.len + 28 * nr - 1) / (28 * nr) + 2;

    /* Step 8: Build b1 (ossifiers) */
    BitArray b1 = ba_create(sp * 28 * 3 + 1000);
    Pos b1_cur = {17, 1};
    StructDef s5 = get_struct(5);
    for (int rep = 0; rep < 3 && !sadd_err; rep++) {
        int dxs[] = {sp * 28 + 6, 398, 342, 370};
        for (int j = 0; j < 4 && !sadd_err; j++)
            b1_cur = sadd(b1_cur, &b1, dxs[j], 1, s5, &sadd_err);
    }
    ba_extend_bg(&b1, 4, 11);

    /* Step 9: Build b2 (center: data word) */
    int num_bgi_repeats = sp * 2 + 1 + 24 * init_len;
    BitArray b2 = ba_create(num_bgi_repeats * 14 + init_len * R110_INIT_LEN + 200);
    for (int i = 0; i < num_bgi_repeats; i++)
        ba_extend(&b2, R110_BGI, 14);
    for (int i = 0; i < init_len; i++) {
        if (init[i] == 0)
            ba_extend(&b2, R110_INIT0, R110_INIT_LEN);
        else
            ba_extend(&b2, R110_INIT1, R110_INIT_LEN);
    }
    ba_extend_bg(&b2, 1, 9);

    int bg_count = 60 - g2[0].dx + g3_pos.x +
                   (g2[0].dy < g3_pos.y ? 8 : 0);
    ba_extend_bg(&b2, 6, bg_count);

    /* Assemble final IC: b1 + b2 + b3 */
    int total = b1.len + b2.len + b3.len;
    int *cells = malloc((size_t)total * sizeof(int));
    memcpy(cells, b1.data, (size_t)b1.len * sizeof(int));
    memcpy(cells + b1.len, b2.data, (size_t)b2.len * sizeof(int));
    memcpy(cells + b1.len + b2.len, b3.data, (size_t)b3.len * sizeof(int));

    fprintf(stderr, "  R110 compiled: b1=%d + b2=%d + b3=%d = %d cells\n",
            b1.len, b2.len, b3.len, total);

    free(b1.data);
    free(b2.data);
    free(b3.data);
    free(g1);
    free(g1_orig);
    free(g2);

    *out_width = total;
    return cells;
}

int *compile_program_to_r110(Instruction *code, int code_len, int *out_width) {
    /* Walk the stack to find the final add's operands */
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
                last_a = a;
                last_b = b;
                stack[++top] = a + b;
            }
            break;
        case OP_HALT:
            break;
        }
    }

    if (last_a < 0) {
        fprintf(stderr, "r110_compile: no add instruction found\n");
        *out_width = 0;
        return NULL;
    }

    int expected = last_a + last_b;
    fprintf(stderr, "R110 single-tape compilation:\n");
    fprintf(stderr, "  final add: %d + %d = %d\n", last_a, last_b, expected);

    /* Build CTS */
    int **rules = NULL;
    int *rule_lens = NULL;
    int num_rules = 0;
    int *init = NULL;
    int init_len = 0;

    build_cts_for_add(last_a, last_b, &rules, &rule_lens, &num_rules,
                      &init, &init_len);

    fprintf(stderr, "  CTS: %d productions, %d-bit data word\n",
            num_rules, init_len);

    /* Compile to R110 */
    int *cells = cts_to_r110(rules, rule_lens, num_rules, init, init_len,
                              out_width);

    /* Cleanup */
    for (int i = 0; i < num_rules; i++)
        free(rules[i]);
    free(rules);
    free(rule_lens);
    free(init);

    return cells;
}
