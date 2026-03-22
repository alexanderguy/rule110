#include "../src/automaton.h"
#include "tap.h"

int main(void) {
    tap_plan(8);

    // Rule 110 = 01101110 in binary
    // index 7 (111) -> 0
    // index 6 (110) -> 1
    // index 5 (101) -> 1
    // index 4 (100) -> 0
    // index 3 (011) -> 1
    // index 2 (010) -> 1
    // index 1 (001) -> 1
    // index 0 (000) -> 0

    tap_ok(rule110_apply(0, 0, 0) == 0, "000 -> 0");
    tap_ok(rule110_apply(0, 0, 1) == 1, "001 -> 1");
    tap_ok(rule110_apply(0, 1, 0) == 1, "010 -> 1");
    tap_ok(rule110_apply(0, 1, 1) == 1, "011 -> 1");
    tap_ok(rule110_apply(1, 0, 0) == 0, "100 -> 0");
    tap_ok(rule110_apply(1, 0, 1) == 1, "101 -> 1");
    tap_ok(rule110_apply(1, 1, 0) == 1, "110 -> 1");
    tap_ok(rule110_apply(1, 1, 1) == 0, "111 -> 0");

    return tap_finish();
}
