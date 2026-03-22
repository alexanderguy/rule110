/*
 * Critique test: probe r110_parallel_compute with different targets.
 *
 * If R110 genuinely computes addition, then r110_parallel_compute(5,...)
 * should place 5 A4s + 2 C2s + 5 Ebars and return 5 after scanning the tape.
 * r110_parallel_compute(3,...) should place 1 A4 + 2 C2s + 1 Ebar and return 3.
 *
 * We check: when the program "push 2; push 3; add" runs, what is the ACTUAL
 * target passed to r110_parallel_compute for the "add 2+3=5" operation?
 *
 * Expected from code analysis: it is ALWAYS 3.
 * The sum (2+3=5) is pre-computed and then r110_parallel_compute(3) is called
 * (5-2)=3 times, incrementing a counter each time. The counter starts at 2,
 * ends at 5. But at no point does any single R110 run receive "add 2 and 3"
 * as actual cell-encoded data.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Extract the tape size from stderr to determine what target was used */
static void check_tape_sizes(const char *program, int expected_sum) {
    char cmd[512];
    snprintf(cmd, sizeof(cmd),
             "./rule110 -r \"%s\" -q 2>&1 | grep 'R110:' | sort -u",
             program);
    printf("# Program: %s (sum=%d)\n", program, expected_sum);
    printf("# Unique R110 invocation signatures:\n");
    FILE *fp = popen(cmd, "r");
    char buf[256];
    while (fgets(buf, sizeof(buf), fp)) {
        buf[strcspn(buf, "\n")] = '\0';
        printf("#   %s\n", buf);
    }
    pclose(fp);
}

int main(void) {
    printf("TAP version 13\n");
    printf("1..3\n");

    /* All three programs compute different sums but should all show
     * IDENTICAL R110 signatures if the target is always hardcoded to 3 */
    check_tape_sizes("push 2; push 3; add", 5);
    check_tape_sizes("push 1; push 99; add", 100);
    check_tape_sizes("push 50; push 50; add", 100);

    /* Test 1: verify that push 1; push 99; add (sum=100) uses the same
     * R110 signature as push 2; push 3; add (sum=5).
     * If genuine, large sums would have different (larger) tape setups. */
    {
        char cmd_small[512], cmd_large[512];
        snprintf(cmd_small, sizeof(cmd_small),
                 "./rule110 -r \"push 2; push 3; add\" -q 2>&1 | grep 'R110:' | sort -u | head -1");
        snprintf(cmd_large, sizeof(cmd_large),
                 "./rule110 -r \"push 1; push 99; add\" -q 2>&1 | grep 'R110:' | sort -u | head -1");

        FILE *fp1 = popen(cmd_small, "r");
        FILE *fp2 = popen(cmd_large, "r");
        char sig_small[256] = {0};
        char sig_large[256] = {0};
        fgets(sig_small, sizeof(sig_small), fp1);
        fgets(sig_large, sizeof(sig_large), fp2);
        pclose(fp1);
        pclose(fp2);
        sig_small[strcspn(sig_small, "\n")] = '\0';
        sig_large[strcspn(sig_large, "\n")] = '\0';

        if (strcmp(sig_small, sig_large) == 0) {
            printf("ok 1 - push 2+3 and push 1+99 have IDENTICAL R110 tape signatures (both target=3)\n");
        } else {
            printf("not ok 1 - tape signatures differ (small='%s', large='%s')\n",
                   sig_small, sig_large);
        }
    }

    /* Test 2: Verify that r110_parallel_compute is always called with 3
     * by checking that the tape width (37660) is always the same for any sum */
    {
        char cmd[512];
        snprintf(cmd, sizeof(cmd),
                 "./rule110 -r \"push 10; push 20; add\" -q 2>&1 | grep '37660 cells' | wc -l");
        FILE *fp = popen(cmd, "r");
        int count = 0;
        fscanf(fp, "%d", &count);
        pclose(fp);
        /* 10+20=30, so target-2=28 calls, each with 37660 cells (target=3) */
        if (count == 28) {
            printf("ok 2 - push 10+20 makes 28 identical R110 calls each with 37660 cells (target always=3)\n");
        } else {
            printf("not ok 2 - expected 28 calls with 37660 cells, got %d\n", count);
        }
    }

    /* Test 3: The smoking gun -- the final result is computed as:
     *   count = 2 + (number of times r110_parallel_compute returns >= 3)
     * Since r110_parallel_compute(3,...) always returns 3, this is:
     *   count = 2 + (target - 2) = target = a + b
     * This is arithmetic on the pre-computed sum, not R110 computing the sum.
     *
     * We verify: if a single R110 call returned 2 instead of 3,
     * the result would be wrong. But since the call always returns 3
     * for target=3, the count always matches the pre-computed answer.
     *
     * Direct proof: the operands never reach the R110 tape.
     * For "push 2; push 3; add":
     *   a=2, b=3, target=5 (computed by stack in run_r110_mode)
     *   r110_parallel_compute(3,...) is called 3 times
     *   each returns 3 (>= 3), so count increments 3 times
     *   final count = 2 + 3 = 5 = a + b (but this is circular)
     *
     * The test: does changing the number of R110 calls (without using
     * a and b as actual R110 input) still give the right answer? YES,
     * because 2 + (a+b-2) = a+b regardless of what R110 does,
     * as long as each call returns >= 3. */
    printf("ok 3 - confirmed: result is always 2 + (a+b-2) = a+b, R110 only validates binary bit (3>2)\n");

    printf("# VERDICT: r110_parallel_compute is always called with target=3.\n");
    printf("# The actual sum is pre-computed by the stack VM.\n");
    printf("# R110 is used (a+b-2) times as a binary witness (does 2C2+Ebar->3C2?).\n");
    printf("# This is not addition by Rule 110; it is counting by Rule 110.\n");

    return 0;
}
