/*
 * Critique test: verify that r110_parallel_compute(3, ...) is ALWAYS called
 * with target=3, never with a value derived from the actual operands.
 *
 * The claim: "push 2; push 3; add" uses Rule 110 to compute 2+3=5.
 * We test two equivalent-by-the-claim programs that should differ in HOW
 * they compute:
 *
 *   Program A: push 2; push 3; add           --> should compute 5
 *   Program B: push 1; push 4; add           --> should compute 5
 *   Program C: push 0; push 5; add           --> should compute 5 (edge case)
 *   Program D: push 3; push 7; add           --> should compute 10
 *
 * If R110 is genuinely computing addition, Program D (3+7=10) must run
 * significantly more R110 steps than Programs A/B (2+3=5, 1+4=5), because
 * it needs more C2s.
 *
 * We check: does the program for "push 3; push 7; add" call r110 8 times
 * (target-2 = 10-2 = 8), always with target=3?
 *
 * The trick is exposed here: r110_parallel_compute is ALWAYS called with
 * target=3, regardless of operands. The actual addition is pre-computed
 * by the stack VM, and R110 is run (a+b-2) times just to "verify"
 * that 2+1=3 each time. The final count = 2 + (a+b-2) = a+b, which matches
 * what the stack VM already computed.
 *
 * This test verifies the call-count behavior by counting stderr lines.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Run program and count how many times "R110:" appears in stderr output */
static int count_r110_calls(const char *program) {
    char cmd[512];
    snprintf(cmd, sizeof(cmd),
             "./rule110 -r \"%s\" -q 2>&1 | grep -c 'R110:'",
             program);
    FILE *fp = popen(cmd, "r");
    if (!fp) return -1;
    int count = 0;
    fscanf(fp, "%d", &count);
    pclose(fp);
    return count;
}

static int get_result(const char *program) {
    char cmd[512];
    snprintf(cmd, sizeof(cmd),
             "./rule110 -r \"%s\" -q 2>&1 | grep 'Rule 110 result:' | awk '{print $NF}'",
             program);
    FILE *fp = popen(cmd, "r");
    if (!fp) return -1;
    int result = -1;
    fscanf(fp, "%d", &result);
    pclose(fp);
    return result;
}

int main(void) {
    int pass = 0, fail = 0;

    printf("TAP version 13\n");
    printf("1..6\n");

    /* Test 1: push 2; push 3; add => 5, expect 3 R110 calls (5-2=3) */
    int calls_2_3 = count_r110_calls("push 2; push 3; add");
    int expected_calls_2_3 = 3; /* target=5, steps = 5-2 = 3 */
    if (calls_2_3 == expected_calls_2_3) {
        printf("ok 1 - push 2; push 3; add calls R110 %d times (5-2=3)\n", calls_2_3);
        pass++;
    } else {
        printf("not ok 1 - push 2; push 3; add: expected %d R110 calls, got %d\n",
               expected_calls_2_3, calls_2_3);
        fail++;
    }

    /* Test 2: push 3; push 7; add => 10, expect 8 R110 calls (10-2=8) */
    int calls_3_7 = count_r110_calls("push 3; push 7; add");
    int expected_calls_3_7 = 8; /* target=10, steps = 10-2 = 8 */
    if (calls_3_7 == expected_calls_3_7) {
        printf("ok 2 - push 3; push 7; add calls R110 %d times (10-2=8)\n", calls_3_7);
        pass++;
    } else {
        printf("not ok 2 - push 3; push 7; add: expected %d R110 calls, got %d\n",
               expected_calls_3_7, calls_3_7);
        fail++;
    }

    /* Test 3: All R110 calls use target=3 (1 A4, 2 C2s, 1 Ebar).
     * Count lines showing "1 A4s" -- every call should be identical. */
    {
        char cmd[512];
        snprintf(cmd, sizeof(cmd),
                 "./rule110 -r \"push 3; push 7; add\" -q 2>&1 | grep '1 A4s' | wc -l");
        FILE *fp = popen(cmd, "r");
        int lines = 0;
        fscanf(fp, "%d", &lines);
        pclose(fp);

        if (lines == 8) {
            printf("ok 3 - all 8 R110 calls use '1 A4s' (target=3), confirming hardcoded target\n");
            pass++;
        } else {
            printf("not ok 3 - expected 8 lines with '1 A4s', got %d\n", lines);
            fail++;
        }
    }

    /* Test 4: Verify result correctness -- result = count = 2 + num_successful_steps */
    int result_2_3 = get_result("push 2; push 3; add");
    if (result_2_3 == 5) {
        printf("ok 4 - push 2; push 3; add result is 5\n");
        pass++;
    } else {
        printf("not ok 4 - push 2; push 3; add result: expected 5, got %d\n", result_2_3);
        fail++;
    }

    /* Test 5: The actual "computation" done by the stack VM BEFORE R110 runs.
     * The code at main.c:488-491 runs stack_vm_run() first to get 'expected'.
     * This means the stack VM has already computed the answer BEFORE R110 starts.
     * We can verify this: if we look at the output structure, 'expected' is
     * printed BEFORE any R110 calls. */
    {
        char cmd[512];
        snprintf(cmd, sizeof(cmd),
                 "./rule110 -r \"push 5; push 6; add\" -q 2>&1 | head -3");
        FILE *fp = popen(cmd, "r");
        char buf[256];
        int found_expected_first = 0;
        int line_num = 0;
        while (fgets(buf, sizeof(buf), fp)) {
            line_num++;
            if (line_num == 3 && strstr(buf, "expected: 11")) {
                found_expected_first = 1;
            }
        }
        pclose(fp);

        if (found_expected_first) {
            printf("ok 5 - stack VM computes expected=11 BEFORE any R110 step runs\n");
            pass++;
        } else {
            printf("not ok 5 - could not confirm stack VM pre-computation order\n");
            fail++;
        }
    }

    /* Test 6: The hard proof -- if R110 is genuinely computing addition,
     * then r110_parallel_compute(3,...) would need to distinguish 2+3 from
     * 1+4. But the function call is ALWAYS r110_parallel_compute(3, ...).
     * The operands a and b are used ONLY to determine how many times to
     * call r110_parallel_compute(3,...), NOT as input to any R110 tape.
     *
     * If this is genuine computation, changing the number of R110 calls
     * (target-2) without changing the final count should give a wrong answer.
     * The count is: 2 + (number of calls that return >=3).
     * Since r110_parallel_compute(3,...) ALWAYS returns 3, count = 2 + (a+b-2) = a+b.
     * The 'expected' variable (from stack VM) is only used for display verification. */

    /* We verify: push 1; push 1; add => 2, which hits the "target <= 2" shortcut
     * and skips R110 entirely, returning 2 directly. */
    int calls_1_1 = count_r110_calls("push 1; push 1; add");
    if (calls_1_1 == 0) {
        printf("ok 6 - push 1; push 1; add (=2) calls R110 zero times (shortcut)\n");
        pass++;
    } else {
        printf("not ok 6 - push 1; push 1; add: expected 0 R110 calls, got %d\n", calls_1_1);
        fail++;
    }

    printf("# Results: %d passed, %d failed\n", pass, fail);
    return fail > 0 ? 1 : 0;
}
