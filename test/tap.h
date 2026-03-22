#ifndef TAP_H
#define TAP_H

#include <stdio.h>
#include <stdlib.h>

static int tap_test_num = 0;
static int tap_fail_count = 0;

static inline void tap_plan(int n) { printf("1..%d\n", n); }

static inline void tap_ok(int pass, const char *desc) {
    tap_test_num++;
    if (pass) {
        printf("ok %d - %s\n", tap_test_num, desc);
    } else {
        printf("not ok %d - %s\n", tap_test_num, desc);
        tap_fail_count++;
    }
}

static inline int tap_finish(void) {
    if (tap_fail_count > 0) {
        printf("# %d test(s) failed\n", tap_fail_count);
        return 1;
    }
    printf("# All tests passed\n");
    return 0;
}

#endif
