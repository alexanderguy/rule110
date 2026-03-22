#include "cyclic_tag.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

CyclicTag *cts_create(int **productions, int *prod_lens, int num_prods, int *initial_data,
                       int data_len) {
    CyclicTag *cts = malloc(sizeof(CyclicTag));
    if (!cts)
        return NULL;

    cts->num_productions = num_prods;
    cts->current_prod = 0;
    cts->step_count = 0;
    cts->halted = 0;
    cts->data_head = 0;

    int cap = data_len < 64 ? 64 : data_len * 2;
    cts->data = malloc((size_t)cap * sizeof(int));
    if (!cts->data) {
        free(cts);
        return NULL;
    }
    cts->data_cap = cap;
    cts->data_len = data_len;
    memcpy(cts->data, initial_data, (size_t)data_len * sizeof(int));

    cts->productions = malloc((size_t)num_prods * sizeof(int *));
    cts->prod_lens = malloc((size_t)num_prods * sizeof(int));
    if (!cts->productions || !cts->prod_lens) {
        free(cts->data);
        free(cts->productions);
        free(cts->prod_lens);
        free(cts);
        return NULL;
    }

    for (int i = 0; i < num_prods; i++) {
        cts->prod_lens[i] = prod_lens[i];
        if (prod_lens[i] > 0) {
            cts->productions[i] = malloc((size_t)prod_lens[i] * sizeof(int));
            memcpy(cts->productions[i], productions[i], (size_t)prod_lens[i] * sizeof(int));
        } else {
            cts->productions[i] = NULL;
        }
    }

    return cts;
}

static void cts_ensure_capacity(CyclicTag *cts, int needed) {
    int total_needed = cts->data_head + cts->data_len + needed;
    if (total_needed <= cts->data_cap)
        return;

    if (cts->data_head > 0 && cts->data_head > cts->data_cap / 4) {
        memmove(cts->data, cts->data + cts->data_head, (size_t)cts->data_len * sizeof(int));
        cts->data_head = 0;
        total_needed = cts->data_len + needed;
        if (total_needed <= cts->data_cap)
            return;
    }

    int new_cap = cts->data_cap;
    while (new_cap < total_needed) {
        if (new_cap > INT_MAX / 2) {
            cts->halted = 1;
            return;
        }
        new_cap *= 2;
    }
    int *new_data = malloc((size_t)new_cap * sizeof(int));
    if (!new_data) {
        cts->halted = 1;
        return;
    }
    memcpy(new_data, cts->data + cts->data_head, (size_t)cts->data_len * sizeof(int));
    free(cts->data);
    cts->data = new_data;
    cts->data_head = 0;
    cts->data_cap = new_cap;
}

void cts_step(CyclicTag *cts) {
    if (cts->halted)
        return;

    if (cts->data_len == 0) {
        cts->halted = 1;
        return;
    }

    int leftmost = cts->data[cts->data_head];

    if (leftmost == 1) {
        int prod_idx = cts->current_prod;
        int plen = cts->prod_lens[prod_idx];
        if (plen > 0) {
            cts_ensure_capacity(cts, plen);
            if (cts->halted)
                return;
            memcpy(cts->data + cts->data_head + cts->data_len, cts->productions[prod_idx],
                   (size_t)plen * sizeof(int));
            cts->data_len += plen;
        }
    }

    cts->data_head++;
    cts->data_len--;

    if (cts->data_len == 0)
        cts->halted = 1;

    cts->current_prod = (cts->current_prod + 1) % cts->num_productions;
    cts->step_count++;
}

void cts_run(CyclicTag *cts, int max_steps) {
    for (int i = 0; i < max_steps && !cts->halted; i++)
        cts_step(cts);
}

const int *cts_get_data(CyclicTag *cts, int *len) {
    *len = cts->data_len;
    return cts->data + cts->data_head;
}

void cts_destroy(CyclicTag *cts) {
    if (!cts)
        return;
    for (int i = 0; i < cts->num_productions; i++)
        free(cts->productions[i]);
    free(cts->productions);
    free(cts->prod_lens);
    free(cts->data);
    free(cts);
}
