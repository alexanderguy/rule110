#include "../src/compiler.h"
#include "../src/cyclic_tag.h"
#include "../src/stack_lang.h"
#include "tap.h"

static void test_tag_system(void) {
    Instruction code[] = {
        {OP_PUSH, 2},
        {OP_PUSH, 3},
        {OP_ADD, 0},
        {OP_HALT, 0},
    };
    TagSystem *ts = compile_to_tag(code, 4);
    tap_ok(ts != NULL, "tag system compiled");
    tap_ok(ts->alphabet_size == 4, "4-symbol alphabet");
    tap_ok(ts->initial_word_len == 7, "initial word length = 2+3+2 = 7");

    int result = tag_system_run(ts, 1000);
    tap_ok(result == 5, "2-tag computes 2+3=5");

    tag_system_destroy(ts);
}

static void test_tag_zero_plus(void) {
    Instruction code[] = {
        {OP_PUSH, 0},
        {OP_PUSH, 3},
        {OP_ADD, 0},
        {OP_HALT, 0},
    };
    TagSystem *ts = compile_to_tag(code, 4);
    int result = tag_system_run(ts, 1000);
    tap_ok(result == 3, "2-tag computes 0+3=3");
    tag_system_destroy(ts);
}

static void test_tag_zero_zero(void) {
    Instruction code[] = {
        {OP_PUSH, 0},
        {OP_PUSH, 0},
        {OP_ADD, 0},
        {OP_HALT, 0},
    };
    TagSystem *ts = compile_to_tag(code, 4);
    int result = tag_system_run(ts, 1000);
    tap_ok(result == 0, "2-tag computes 0+0=0");
    tag_system_destroy(ts);
}

static void test_cts_small(void) {
    /* Test the 2-tag -> CTS reduction on a trivial 2-tag system first.
     * 2-symbol alphabet: a(0) -> a a (len 2), H(1) -> empty (len 0).
     * Initial word: a H.
     * 2-tag trace: read a, append "a a", delete 2 -> "a a". Done (no H).
     * Result: 2 a's.
     *
     * CTS encoding: N=2, so 2*N=4 productions.
     * P0 (for a) = encode "a a" = 10 10 = [1,0,1,0]
     * P1 (for H) = empty
     * P2, P3 = empty (second-symbol consumption)
     *
     * Initial CTS word: encode "a H" = 10 01 = [1,0,0,1]
     *
     * CTS trace (4 steps = 1 tag step):
     * Step 0: bit=1, prod=0, append [1,0,1,0], delete -> [0,0,1,1,0,1,0]
     * Step 1: bit=0, prod=1, skip, delete -> [0,1,1,0,1,0]
     * Step 2: bit=0, prod=2, skip, delete -> [1,1,0,1,0]
     * Step 3: bit=1, prod=3, prod is empty, skip, delete -> [1,0,1,0]
     * Wait, prod 3 is empty but bit is 1. So append empty. Delete.
     * Result: [1,0,1,0] = encode "a a" = 2 a's. Correct!
     *
     * Next 4 CTS steps (another tag step):
     * Step 4: bit=1, prod=0, append [1,0,1,0] -> [0,1,0,1,0,1,0]
     * Step 5: bit=0, prod=1, skip -> [1,0,1,0,1,0]
     * Step 6: bit=1, prod=2, prod empty, append nothing -> [0,1,0,1,0]
     * Step 7: bit=0, prod=3, skip -> [1,0,1,0]
     * Result: [1,0,1,0] = "a a" = still 2 a's. Stable!
     */
    int p0_data[] = {1, 0, 1, 0};
    int *prods[] = {p0_data, NULL, NULL, NULL};
    int plens[] = {4, 0, 0, 0};
    int init[] = {1, 0, 0, 1};

    CyclicTag *cts = cts_create(prods, plens, 4, init, 4);
    cts_run(cts, 4);

    int len;
    const int *data = cts_get_data(cts, &len);

    /* Should be [1,0,1,0] after 4 steps */
    tap_ok(len == 4 && data[0] == 1 && data[1] == 0 && data[2] == 1 && data[3] == 0,
           "CTS 2-tag reduction: a H -> a a after 1 tag step");

    /* Decode: count chunks where bit 0 is set */
    int count = 0;
    for (int i = 0; i < len / 2; i++) {
        if (data[i * 2] == 1)
            count++;
    }
    tap_ok(count == 2, "CTS decode: 2 a's");

    cts_destroy(cts);
}

static void test_cts_compilation(void) {
    Instruction code[] = {
        {OP_PUSH, 2},
        {OP_PUSH, 3},
        {OP_ADD, 0},
        {OP_HALT, 0},
    };
    CompileResult *cr = compile_to_cts(code, 4);
    tap_ok(cr != NULL, "CTS compiled");

    /* 2-tag takes ~4 steps for A=2,B=3. Each tag step = 2*4 = 8 CTS steps.
     * Run plenty to ensure completion. After completion the word is stable. */
    cts_run(cr->cts, 10000);

    int result = decode_cts_result(cr);
    tap_ok(result == 5, "CTS computes 2+3=5");

    compile_result_destroy(cr);
}

static void test_cts_zero_plus(void) {
    Instruction code[] = {
        {OP_PUSH, 0},
        {OP_PUSH, 3},
        {OP_ADD, 0},
        {OP_HALT, 0},
    };
    CompileResult *cr = compile_to_cts(code, 4);
    cts_run(cr->cts, 10000);
    int result = decode_cts_result(cr);
    tap_ok(result == 3, "CTS computes 0+3=3");
    compile_result_destroy(cr);
}

static void test_cts_larger(void) {
    Instruction code[] = {
        {OP_PUSH, 10},
        {OP_PUSH, 20},
        {OP_ADD, 0},
        {OP_HALT, 0},
    };
    CompileResult *cr = compile_to_cts(code, 4);
    cts_run(cr->cts, 100000);
    int result = decode_cts_result(cr);
    tap_ok(result == 30, "CTS computes 10+20=30");
    compile_result_destroy(cr);
}

int main(void) {
    tap_plan(12);

    test_tag_system();
    test_tag_zero_plus();
    test_tag_zero_zero();
    test_cts_small();
    test_cts_compilation();
    test_cts_zero_plus();
    test_cts_larger();

    return tap_finish();
}
