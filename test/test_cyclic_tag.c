#include "../src/cyclic_tag.h"
#include "tap.h"
#include <string.h>

static int arrays_equal(const int *a, const int *b, int n) {
    for (int i = 0; i < n; i++) {
        if (a[i] != b[i])
            return 0;
    }
    return 1;
}

static void test_basic_two_productions(void) {
    int p0[] = {1, 1};
    int p1[] = {1, 0};
    int *prods[] = {p0, p1};
    int plens[] = {2, 2};
    int init[] = {1};

    CyclicTag *cts = cts_create(prods, plens, 2, init, 1);
    tap_ok(cts != NULL, "cts created");

    int len;
    const int *d;

    // Step 0: data=1, prod=0 -> read 1, append [1,1], delete -> data=11, prod=1
    cts_step(cts);
    d = cts_get_data(cts, &len);
    int exp0[] = {1, 1};
    tap_ok(len == 2 && arrays_equal(d, exp0, 2), "step 0: data=11");

    // Step 1: data=11, prod=1 -> read 1, append [1,0], delete -> data=110, prod=0
    cts_step(cts);
    d = cts_get_data(cts, &len);
    int exp1[] = {1, 1, 0};
    tap_ok(len == 3 && arrays_equal(d, exp1, 3), "step 1: data=110");

    // Step 2: data=110, prod=0 -> read 1, append [1,1], delete -> data=1011, prod=1
    cts_step(cts);
    d = cts_get_data(cts, &len);
    int exp2[] = {1, 0, 1, 1};
    tap_ok(len == 4 && arrays_equal(d, exp2, 4), "step 2: data=1011");

    // Step 3: data=1011, prod=1 -> read 1, append [1,0], delete -> data=01110, prod=0
    cts_step(cts);
    d = cts_get_data(cts, &len);
    int exp3[] = {0, 1, 1, 1, 0};
    tap_ok(len == 5 && arrays_equal(d, exp3, 5), "step 3: data=01110");

    // Step 4: data=01110, prod=0 -> read 0, no append, delete -> data=1110, prod=1
    cts_step(cts);
    d = cts_get_data(cts, &len);
    int exp4[] = {1, 1, 1, 0};
    tap_ok(len == 4 && arrays_equal(d, exp4, 4), "step 4: data=1110");

    cts_destroy(cts);
}

static void test_empty_production(void) {
    int p0[] = {1};
    int *p1 = NULL;
    int *prods[] = {p0, p1};
    int plens[] = {1, 0};
    int init[] = {1, 0};

    CyclicTag *cts = cts_create(prods, plens, 2, init, 2);

    // Step 0: data=10, prod=0 -> read 1, append [1], delete -> data=01, prod=1
    cts_step(cts);
    int len;
    const int *d = cts_get_data(cts, &len);
    int exp0[] = {0, 1};
    tap_ok(len == 2 && arrays_equal(d, exp0, 2), "empty prod step 0: data=01");

    // Step 1: data=01, prod=1 -> read 0, no append, delete -> data=1, prod=0
    cts_step(cts);
    d = cts_get_data(cts, &len);
    int exp1[] = {1};
    tap_ok(len == 1 && arrays_equal(d, exp1, 1), "empty prod step 1: data=1");

    // Step 2: data=1, prod=0 -> read 1, append [1], delete -> data=1, prod=1
    cts_step(cts);
    d = cts_get_data(cts, &len);
    int exp2[] = {1};
    tap_ok(len == 1 && arrays_equal(d, exp2, 1), "empty prod step 2: data=1 (loops)");

    cts_destroy(cts);
}

static void test_halt(void) {
    int *p0 = NULL;
    int *prods[] = {p0};
    int plens[] = {0};
    int init[] = {0};

    CyclicTag *cts = cts_create(prods, plens, 1, init, 1);

    cts_step(cts);
    tap_ok(cts->halted == 1, "halts when data word empties");
    tap_ok(cts->step_count == 1, "step count is 1");

    cts_destroy(cts);
}

static void test_run_with_limit(void) {
    int p0[] = {1, 1};
    int p1[] = {1, 0};
    int *prods[] = {p0, p1};
    int plens[] = {2, 2};
    int init[] = {1};

    CyclicTag *cts = cts_create(prods, plens, 2, init, 1);
    cts_run(cts, 3);
    tap_ok(cts->step_count == 3, "run stops at max_steps");
    tap_ok(!cts->halted, "not halted after 3 steps");

    cts_destroy(cts);
}

int main(void) {
    tap_plan(13);

    test_basic_two_productions();
    test_empty_production();
    test_halt();
    test_run_with_limit();

    return tap_finish();
}
