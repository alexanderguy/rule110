#ifndef CYCLIC_TAG_H
#define CYCLIC_TAG_H

typedef struct {
    int *data;
    int data_len;
    int data_cap;
    int data_head;
    int **productions;
    int *prod_lens;
    int num_productions;
    int current_prod;
    int step_count;
    int halted;
} CyclicTag;

CyclicTag *cts_create(int **productions, int *prod_lens, int num_prods, int *initial_data,
                       int data_len);
void cts_step(CyclicTag *cts);
void cts_run(CyclicTag *cts, int max_steps);
const int *cts_get_data(CyclicTag *cts, int *len);
void cts_destroy(CyclicTag *cts);

#endif
