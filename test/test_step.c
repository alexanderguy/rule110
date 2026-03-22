#include "../src/automaton.h"
#include "tap.h"
#include <string.h>

static int arrays_equal(const int *a, const int *b, int n) {
    for (int i = 0; i < n; i++) {
        if (a[i] != b[i])
            return 0;
    }
    return 1;
}

int main(void) {
    tap_plan(6);

    // Single cell at right edge, width 8
    // Gen 0: 00000001
    // Rule 110 with boundary=0:
    //   pos 0: rule(0,0,0)=0
    //   pos 1: rule(0,0,0)=0
    //   ...
    //   pos 5: rule(0,0,0)=0
    //   pos 6: rule(0,0,1)=1
    //   pos 7: rule(0,1,0)=1
    // Gen 1: 00000011

    Automaton *a = automaton_create(8, PRESET_SINGLE_RIGHT);
    tap_ok(a != NULL, "automaton created");

    int expected0[] = {0, 0, 0, 0, 0, 0, 0, 1};
    tap_ok(arrays_equal(a->cells, expected0, 8), "gen 0 is single right");

    automaton_step(a);
    int expected1[] = {0, 0, 0, 0, 0, 0, 1, 1};
    tap_ok(arrays_equal(a->cells, expected1, 8), "gen 1 grows leftward");

    // Check ages after step
    tap_ok(a->ages[7] == 2, "age of persistent cell increments");
    tap_ok(a->ages[6] == 1, "age of newly born cell is 1");
    tap_ok(a->ages[5] == 0, "age of dead cell is 0");

    automaton_destroy(a);
    return tap_finish();
}
