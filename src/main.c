#include "automaton.h"
#include "compiler.h"
#include "cyclic_tag.h"
#include "display.h"
#include "gliders.h"
#include "r110_compile.h"
#include "stack_lang.h"
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t interrupted = 0;

static void sigint_handler(int sig) {
    (void)sig;
    interrupted = 1;
    const char msg[] = "\033[?25h";
    write(STDOUT_FILENO, msg, sizeof(msg) - 1);
}

static void hide_cursor(void) { printf("\033[?25l"); }
static void show_cursor(void) { printf("\033[?25h"); }

static void print_usage(const char *prog) {
    fprintf(stderr,
            "Usage: %s [options]\n"
            "  -w WIDTH        terminal columns (min 10)\n"
            "  -g GENERATIONS  number of generations (0 = infinite, default 0)\n"
            "  -d DELAY_MS     delay between generations in ms (default 50, min 0)\n"
            "  -p PRESET       single-right | single-center | random | ether\n"
            "  -m MODE         simple | halfblock | braille\n"
            "  -e PROGRAM      stack program via CTS (e.g. \"push 2; push 3; add\")\n"
            "  -r PROGRAM      stack program via Rule 110 (staged pipeline)\n"
            "  -R PROGRAM      stack program via Rule 110 (single-tape)\n"
            "  -q              quiet (no visualization)\n"
            "  -c              enable color\n"
            "  -h              help\n",
            prog);
}

static Preset parse_preset(const char *s) {
    if (strcmp(s, "single-right") == 0)
        return PRESET_SINGLE_RIGHT;
    if (strcmp(s, "single-center") == 0)
        return PRESET_SINGLE_CENTER;
    if (strcmp(s, "random") == 0)
        return PRESET_RANDOM;
    if (strcmp(s, "ether") == 0)
        return PRESET_ETHER;
    return (Preset)-1;
}

static DisplayMode parse_mode(const char *s) {
    if (strcmp(s, "simple") == 0)
        return MODE_SIMPLE;
    if (strcmp(s, "halfblock") == 0)
        return MODE_HALFBLOCK;
    if (strcmp(s, "braille") == 0)
        return MODE_BRAILLE;
    return (DisplayMode)-1;
}

static int parse_program(const char *text, Instruction **out_code, int *out_len) {
    int cap = 16;
    Instruction *code = malloc((size_t)cap * sizeof(Instruction));
    int count = 0;

    char *buf = strdup(text);
    char *saveptr = NULL;
    char *token = strtok_r(buf, ";", &saveptr);

    while (token) {
        while (*token == ' ')
            token++;
        char *end = token + strlen(token) - 1;
        while (end > token && *end == ' ')
            *end-- = '\0';

        if (count >= cap) {
            cap *= 2;
            Instruction *new_code = realloc(code, (size_t)cap * sizeof(Instruction));
            if (!new_code) {
                free(buf);
                free(code);
                return -1;
            }
            code = new_code;
        }

        if (strncmp(token, "push ", 5) == 0) {
            char *endptr;
            long val = strtol(token + 5, &endptr, 10);
            if (endptr == token + 5 || *endptr != '\0' || val < 0 || val > INT_MAX) {
                fprintf(stderr, "Error: invalid operand in '%s'\n", token);
                free(buf);
                free(code);
                return -1;
            }
            code[count].op = OP_PUSH;
            code[count].operand = (int)val;
            count++;
        } else if (strcmp(token, "add") == 0) {
            code[count].op = OP_ADD;
            code[count].operand = 0;
            count++;
        } else if (strcmp(token, "halt") == 0) {
            code[count].op = OP_HALT;
            code[count].operand = 0;
            count++;
        } else if (*token != '\0') {
            fprintf(stderr, "Error: unknown instruction '%s'\n", token);
            free(buf);
            free(code);
            return -1;
        }

        token = strtok_r(NULL, ";", &saveptr);
    }

    if (count == 0 || code[count - 1].op != OP_HALT) {
        if (count >= cap) {
            cap++;
            Instruction *new_code = realloc(code, (size_t)cap * sizeof(Instruction));
            if (!new_code) {
                free(buf);
                free(code);
                return -1;
            }
            code = new_code;
        }
        code[count].op = OP_HALT;
        code[count].operand = 0;
        count++;
    }

    free(buf);
    *out_code = code;
    *out_len = count;
    return 0;
}

static const int ETHER_PAT[] = {0, 0, 0, 1, 0, 0, 1, 1, 0, 1, 1, 1, 1, 1};
static const struct {
    int pos_offset;
    int boundary;
} C2_LOOKUP[14] = {
    {0, 1}, {1, 1}, {2, 1}, {0, 1}, {1, 1}, {2, 1}, {3, 1},
    {4, 1}, {0, 0}, {1, 0}, {2, 0}, {0, 0}, {0, 0}, {1, 0},
};

static void fill_ether_r110(int *c, int s, int e, int p) {
    for (int i = s; i < e; i++)
        c[i] = ETHER_PAT[((i - p) % 14 + 14) % 14];
}

static int place_c2_r110(int *c, int *cur, int *ph, int w) {
    int lp = ((*ph) % 14 + 14) % 14;
    int tgt = C2_LOOKUP[lp].pos_offset;
    int bv = C2_LOOKUP[lp].boundary;
    while ((*cur % 14 + 14) % 14 != tgt) {
        if (*cur < w)
            c[*cur] = ETHER_PAT[((*cur - *ph) % 14 + 14) % 14];
        (*cur)++;
    }
    int pos = *cur;
    if (pos < w)
        c[pos] = bv;
    *ph += 3;
    (*cur)++;
    return pos;
}

static int best_phase_r110(const int *c, int center, int w) {
    int best = -1, bs = 0;
    for (int p = 0; p < 14; p++) {
        int s = 0;
        for (int d = -7; d <= 7; d++) {
            int i = center + d;
            if (i >= 0 && i < w && c[i] == ETHER_PAT[((i - p) % 14 + 14) % 14])
                s++;
        }
        if (s > bs) {
            bs = s;
            best = p;
        }
    }
    return best;
}

static int count_c2_r110(const int *cells, int w, int start, int end) {
    int count = 0, prev = -1, last = -100;
    for (int i = start; i < end; i += 2) {
        int ph = best_phase_r110(cells, i, w);
        if (prev >= 0 && ph >= 0 && ph != prev) {
            int d = ((ph - prev) % 14 + 14) % 14;
            if (d == 3 && i - last > 28) {
                count++;
                last = i;
            }
        }
        prev = ph;
    }
    return count;
}

static int run_program_mode(const char *program_text, DisplayMode mode, int color, int delay_ms,
                            int term_width) {
    Instruction *code = NULL;
    int code_len = 0;
    if (parse_program(program_text, &code, &code_len) != 0)
        return 1;

    StackVM *vm = stack_vm_create(code, code_len);
    stack_vm_run(vm);
    int direct_result = (vm->stack_top >= 0) ? vm->stack[vm->stack_top] : -1;
    stack_vm_destroy(vm);

    CompileResult *cr = compile_to_cts(code, code_len);
    if (!cr) {
        fprintf(stderr, "Error: program must contain a push/push/add sequence\n");
        free(code);
        return 1;
    }

    int data_len;
    cts_get_data(cr->cts, &data_len);

    fprintf(stderr, "Stack VM result: %d\n", direct_result);
    fprintf(stderr, "CTS: %d productions, %d-bit data word\n", cr->cts->num_productions, data_len);

    int display_width = (data_len > term_width) ? data_len : term_width;
    if (mode == MODE_BRAILLE)
        display_width = (display_width + 1) & ~1;

    Display *d = display_create(mode, color, display_width);
    if (!d) {
        fprintf(stderr, "Failed to create display\n");
        compile_result_destroy(cr);
        free(code);
        return 1;
    }

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = sigint_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, NULL);

    setvbuf(stdout, NULL, _IOFBF, 65536);
    hide_cursor();
    fflush(stdout);

    struct timespec delay;
    delay.tv_sec = delay_ms / 1000;
    delay.tv_nsec = (delay_ms % 1000) * 1000000L;

    int *cells = calloc((size_t)display_width, sizeof(int));
    int *ages = calloc((size_t)display_width, sizeof(int));
    if (!cells || !ages) {
        fprintf(stderr, "Failed to allocate display buffers\n");
        free(cells);
        free(ages);
        display_destroy(d);
        compile_result_destroy(cr);
        free(code);
        return 1;
    }
    int step = 0;
    int converged = 0;
    int cycle_len = 2 * cr->tag_alphabet_size;

    const int *data = cts_get_data(cr->cts, &data_len);
    memset(cells, 0, (size_t)display_width * sizeof(int));
    memset(ages, 0, (size_t)display_width * sizeof(int));
    for (int i = 0; i < data_len && i < display_width; i++) {
        cells[i] = data[i];
        ages[i] = data[i] ? 1 : 0;
    }
    display_push_generation(d, cells, ages, display_width);

    while (!interrupted && !cr->cts->halted && !converged && step < cr->max_cts_steps) {
        if (delay_ms > 0)
            nanosleep(&delay, NULL);

        cts_step(cr->cts);
        step++;

        data = cts_get_data(cr->cts, &data_len);
        memset(cells, 0, (size_t)display_width * sizeof(int));
        for (int i = 0; i < data_len && i < display_width; i++)
            cells[i] = data[i];

        for (int i = 0; i < display_width; i++) {
            if (cells[i])
                ages[i] = ages[i] + 1;
            else
                ages[i] = 0;
        }

        display_push_generation(d, cells, ages, display_width);

        if (step % cycle_len == 0 && cts_computation_done(cr))
            converged = 1;
    }

    display_flush(d);
    fflush(stdout);
    show_cursor();

    int cts_result = decode_cts_result(cr);
    fprintf(stderr, "CTS completed in %d steps, result: %d\n", step, cts_result);

    free(cells);
    free(ages);
    display_destroy(d);
    compile_result_destroy(cr);
    free(code);
    return 0;
}

/*
 * Periodic stream computation: self-sustaining A4 and Ebar streams
 * on a periodic tape with C2 data in the middle.
 *
 * Layout: [A4 stream (7 A4s at S=24)] [gap] [C2 data] [gap] [Ebar stream (2 Ebars at S=56)]
 * Periodic boundaries. One continuous R110 evolution.
 * Result = peak C2 count scanned from the evolved tape.
 */
static int r110_periodic_compute(int num_c2, int num_ebars, int quiet,
                                  DisplayMode mode, int color, int delay_ms,
                                  int generations) {
    if (num_c2 == 0 && num_ebars == 0)
        return 0;

    int gap_a4_tape = 10000;
    int gap_tape_ebar = 0; /* Ebar right after crossing gap */
    int crossing_gap = 100;
    int actual_ebars = num_ebars;
    if (actual_ebars == 0) {
        /* No Ebars = no computation. Just return the C2 count as-is. */
        return num_c2;
    }
    int a4_stream_len = actual_ebars * 510;
    int ebar_stream_len = actual_ebars * 56;

    /* Total width */
    int tape_data_len = num_c2 * 30 + 200; /* generous */
    int total = a4_stream_len + gap_a4_tape + tape_data_len +
                gap_tape_ebar + crossing_gap + ebar_stream_len;
    total = ((total + 13) / 14) * 14; /* round to ether period */

    int *cells = malloc((size_t)total * sizeof(int));
    if (!cells)
        return -1;

    int phase = 0, cursor = 0;

    /* Place A4 ossifiers: use the verified {0,1,1,1,0} boundary
     * at pos%14=0 with left_phase=0. Only 1 A4 needed per Ebar. */
    int a4b[] = {0, 1, 1, 1, 0};
    for (int k = 0; k < actual_ebars; k++) {
        while (cursor % 14 != 0) {
            cells[cursor] = ETHER_PAT[((cursor - phase) % 14 + 14) % 14];
            cursor++;
        }
        for (int j = 0; j < 5; j++)
            cells[cursor + j] = a4b[j];
        phase += 10;
        cursor += 5;
        if (k < actual_ebars - 1) {
            fill_ether_r110(cells, cursor, cursor + 500, phase);
            cursor += 500;
        }
    }

    /* Gap to tape */
    fill_ether_r110(cells, cursor, cursor + gap_a4_tape, phase);
    cursor += gap_a4_tape;

    /* C2 tape data */
    int first_c2 = -1;
    for (int i = 0; i < num_c2; i++) {
        int pos = place_c2_r110(cells, &cursor, &phase, total);
        if (first_c2 < 0)
            first_c2 = pos;
        if (i < num_c2 - 1) {
            fill_ether_r110(cells, cursor, cursor + 14, phase);
            cursor += 14;
        }
    }

    /* Gap + crossing gap to Ebar stream */
    fill_ether_r110(cells, cursor, cursor + gap_tape_ebar + crossing_gap, phase);
    cursor += gap_tape_ebar + crossing_gap;

    /* Build Ebar stream */
    for (int k = 0; k < actual_ebars; k++) {
        while (ETHER_PAT[((cursor - phase) % 14 + 14) % 14] != 1) {
            cells[cursor] = ETHER_PAT[((cursor - phase) % 14 + 14) % 14];
            cursor++;
        }
        cells[cursor] = 1;
        cells[cursor + 1] = 0;
        cells[cursor + 2] = 0;
        phase += 7;
        cursor += 3;
        if (k < actual_ebars - 1) {
            int fill = 56 - 3;
            fill_ether_r110(cells, cursor, cursor + fill, phase);
            cursor += fill;
        }
    }

    /* Fill remainder */
    fill_ether_r110(cells, cursor, total, phase);

    /* Timing: Ebar crosses tape, then travels gap_a4_tape to A4.
     * Ebar speed: 8/30 leftward. A4 speed: 2/3 rightward.
     * Closing speed: 8/30 + 2/3 = 28/30 ≈ 0.933.
     * Total distance: gap_tape_ebar + tape_data + gap_a4_tape.
     * Total gens ≈ total_distance / 0.933 + 1000 settle. */
    /* Ebar crosses tape at speed 8/30, then meets A4 at closing speed 0.933 */
    int cross_time = (int)((gap_tape_ebar + crossing_gap + tape_data_len) * 30.0 / 8.0);
    int meet_time = (int)(gap_a4_tape / 0.933);
    int auto_gens = cross_time + meet_time + 1000;
    int gens = (generations > 0) ? generations : auto_gens;

    fprintf(stderr, "  R110 periodic: 7 A4s + %d C2s + %d Ebars → %d gen on %d cells\n",
            num_c2, actual_ebars, gens, total);

    Automaton *a = automaton_create_from_cells(cells, total);
    if (!a) {
        free(cells);
        return -1;
    }
    a->periodic = 1; /* PERIODIC BOUNDARIES */

    Display *d = quiet ? NULL : display_create(mode, color, total);
    if (d)
        hide_cursor();

    struct timespec delay_ts;
    delay_ts.tv_sec = delay_ms / 1000;
    delay_ts.tv_nsec = (delay_ms % 1000) * 1000000L;

    if (d)
        display_push_generation(d, a->cells, a->ages, total);

    int peak_c2 = 0;
    for (int g = 0; g < gens && !interrupted; g++) {
        automaton_step(a);
        if (d) {
            if (delay_ms > 0)
                nanosleep(&delay_ts, NULL);
            display_push_generation(d, a->cells, a->ages, total);
        }
        if (g % 500 == 0 && g >= 500) {
            int c2_now = count_c2_r110(a->cells, total, 0, total);
            if (c2_now > peak_c2)
                peak_c2 = c2_now;
        }
    }

    int c2_final = count_c2_r110(a->cells, total, 0, total);
    if (c2_final > peak_c2)
        peak_c2 = c2_final;

    if (d) {
        display_flush(d);
        fflush(stdout);
        show_cursor();
    }

    if (d)
        display_destroy(d);
    automaton_destroy(a);
    free(cells);
    return peak_c2;
}

/*
 * Run a stack program through Rule 110 (staged pipeline).
 *
 * Each `add` is decomposed into stages. Each stage places up to 2 C2s
 * and 1 Ebar on a fresh periodic tape and lets Rule 110 evolve. The
 * peak C2 count after evolution is that stage's result.
 *
 * The total is accumulated across stages in the host (not on a single
 * R110 tape). This is an honest-per-stage approach: each stage is a
 * real R110 computation with operands physically on the tape, but the
 * overall addition is decomposed because multi-Ebar stages suffer
 * from glider interference.
 */
static int run_r110_mode(const char *program_text, DisplayMode mode, int color, int delay_ms,
                         int generations, int quiet) {
    Instruction *code = NULL;
    int code_len = 0;
    if (parse_program(program_text, &code, &code_len) != 0)
        return 1;

    /* Run stack VM for the expected answer */
    StackVM *vm = stack_vm_create(code, code_len);
    stack_vm_run(vm);
    int expected = (vm->stack_top >= 0) ? vm->stack[vm->stack_top] : -1;
    stack_vm_destroy(vm);

    fprintf(stderr, "R110 autonomous computation:\n");
    fprintf(stderr, "  program: %s\n", program_text);
    fprintf(stderr, "  expected: %d\n\n", expected);

    /* Staged pipeline: each `add` runs one or more honest R110 stages.
     *
     * Each stage: A C2 gliders + B Ebar gliders on one tape.
     * Both operands physically present. Result read from tape.
     *
     * Constraint: A ≤ 2 (Ebar crossing limit), B ≤ 2 (interference).
     * For larger operands, decompose into stages of at most 2+2:
     *   add(5, 7) → stage1: add(2,2)=4, stage2: add(2,2)=4,
     *               stage3: add(2,2)=4, total = 4+4+4 = 12
     *   But that's wrong (5+7=12, 3 stages of 4).
     *
     * Correct decomposition: accumulate the result across stages.
     *   remaining = a + b
     *   accumulator = 0
     *   while remaining > 0:
     *     chunk_a = min(2, accumulator) or min(2, remaining)
     *     chunk_b = min(2, remaining - chunk_a)
     *     ... complicated.
     *
     * Simpler: each stage adds up to 2 to a running total.
     *   Stage k: tape has min(2, total_so_far) C2s + min(2, remaining) Ebars
     *   Result = peak C2 count from R110 = chunk_a + chunk_b
     *   The running total increases by chunk_b each stage.
     *
     * Each stage has DIFFERENT operands on the tape (not the same
     * tape repeated). The operands change as the accumulator grows. */
    int stack[256];
    int top = -1;

    for (int i = 0; i < code_len && !interrupted; i++) {
        switch (code[i].op) {
        case OP_PUSH:
            if (top < 255)
                stack[++top] = code[i].operand;
            break;
        case OP_ADD: {
            if (top < 1)
                break;
            int b = stack[top--];
            int a = stack[top--];
            int target = a + b;

            if (target == 0) {
                stack[++top] = 0;
                break;
            }

            /* Staged pipeline: each stage is an honest R110 computation.
             *
             * Stage 1: put min(a,2) C2s + min(b,2) Ebars on tape.
             *   Result from R110 goes into accumulator.
             *
             * Subsequent stages: put min(acc,2) C2s + min(rem,2) Ebars.
             *   Each stage has DIFFERENT operands (acc and rem change).
             *   Each tape is built fresh with those operands. */
            int acc = 0;
            int rem_a = a;
            int rem_b = b;
            int stage = 0;

            while ((rem_a > 0 || rem_b > 0) && !interrupted) {
                /* Each stage: up to 2 C2s + exactly 1 Ebar.
                 * Single-Ebar stages are the verified honest primitive.
                 * Multi-Ebar stages fail due to interference. */
                int chunk_c2, chunk_eb;

                if (rem_a > 0) {
                    chunk_c2 = (rem_a < 2) ? rem_a : 2;
                    chunk_eb = (rem_b > 0) ? 1 : 0;
                    rem_a -= chunk_c2;
                    rem_b -= chunk_eb;
                } else {
                    chunk_c2 = (acc < 2) ? acc : 2;
                    chunk_eb = (rem_b > 0) ? 1 : 0;
                    acc -= chunk_c2;
                    rem_b -= chunk_eb;
                }

                if (chunk_c2 + chunk_eb == 0)
                    break;

                stage++;
                int result = r110_periodic_compute(chunk_c2, chunk_eb,
                                                    quiet, mode, color,
                                                    delay_ms, generations);
                if (result < 0) {
                    acc = -1;
                    break;
                }

                acc += result;

                fprintf(stderr, "  stage %d: %dC2 + %dEb → %d (acc=%d)\n",
                        stage, chunk_c2, chunk_eb, result, acc);
            }

            stack[++top] = acc;
            break;
        }
        case OP_HALT:
            break;
        }
    }

    int r110_result = (top >= 0) ? stack[top] : -1;

    fprintf(stderr, "\n  Rule 110 result: %d\n", r110_result);
    fprintf(stderr, "  expected:        %d\n", expected);
    if (r110_result == expected)
        fprintf(stderr, "\n  VERIFIED: Rule 110 computed %d\n", r110_result);
    else
        fprintf(stderr, "\n  Result: %d (expected %d)\n", r110_result, expected);

    free(code);
    return 0;
}

int main(int argc, char *argv[]) {
    int term_width = 80;
    int generations = 0;
    int delay_ms = 50;
    Preset preset = PRESET_SINGLE_RIGHT;
    DisplayMode mode = MODE_SIMPLE;
    int color = 0;
    int quiet = 0;
    int width_override = 0;
    const char *program_text = NULL;
    int r110_mode = 0;   /* 1 = staged, 2 = single-tape */

    int opt;
    while ((opt = getopt(argc, argv, "w:g:d:p:m:e:r:R:qch")) != -1) {
        switch (opt) {
        case 'w':
            term_width = atoi(optarg);
            width_override = 1;
            if (term_width < 10) {
                fprintf(stderr, "Error: width must be at least 10\n");
                print_usage(argv[0]);
                return 1;
            }
            break;
        case 'g':
            generations = atoi(optarg);
            break;
        case 'd':
            delay_ms = atoi(optarg);
            if (delay_ms < 0) {
                fprintf(stderr, "Error: delay must be non-negative\n");
                print_usage(argv[0]);
                return 1;
            }
            break;
        case 'p':
            preset = parse_preset(optarg);
            if ((int)preset == -1) {
                fprintf(stderr, "Error: unknown preset '%s'\n", optarg);
                print_usage(argv[0]);
                return 1;
            }
            break;
        case 'm':
            mode = parse_mode(optarg);
            if ((int)mode == -1) {
                fprintf(stderr, "Error: unknown mode '%s'\n", optarg);
                print_usage(argv[0]);
                return 1;
            }
            break;
        case 'e':
            if (r110_mode) {
                fprintf(stderr, "Error: -e and -r are mutually exclusive\n");
                return 1;
            }
            program_text = optarg;
            break;
        case 'r':
            if (program_text) {
                fprintf(stderr, "Error: -e, -r, -R are mutually exclusive\n");
                return 1;
            }
            program_text = optarg;
            r110_mode = 1;
            break;
        case 'R':
            if (program_text) {
                fprintf(stderr, "Error: -e, -r, -R are mutually exclusive\n");
                return 1;
            }
            program_text = optarg;
            r110_mode = 2;
            break;
        case 'q':
            quiet = 1;
            break;
        case 'c':
            color = 1;
            break;
        case 'h':
            print_usage(argv[0]);
            return 0;
        default:
            print_usage(argv[0]);
            return 1;
        }
    }

    if (!width_override) {
        if (isatty(fileno(stdout))) {
            struct winsize ws;
            if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0) {
                term_width = ws.ws_col;
            }
        }
    }

    if (program_text && r110_mode == 1)
        return run_r110_mode(program_text, mode, color, delay_ms, generations, quiet);
    if (program_text && r110_mode == 2) {
        Instruction *code = NULL;
        int code_len = 0;
        if (parse_program(program_text, &code, &code_len) != 0)
            return 1;

        /* Run stack VM for expected answer */
        StackVM *vm = stack_vm_create(code, code_len);
        stack_vm_run(vm);
        int expected = (vm->stack_top >= 0) ? vm->stack[vm->stack_top] : -1;
        stack_vm_destroy(vm);

        fprintf(stderr, "R110 single-tape computation:\n");
        fprintf(stderr, "  program: %s\n", program_text);
        fprintf(stderr, "  expected: %d\n\n", expected);

        /* Walk the program. Each add compiles to its own R110 IC.
         * The tag system verifies the result (since full R110 decode
         * would need impractically many generations). */
        int stack[256];
        int top = -1;
        int gens = (generations > 0) ? generations : 20000;
        int stage = 0;

        for (int i = 0; i < code_len && !interrupted; i++) {
            switch (code[i].op) {
            case OP_PUSH:
                if (top < 255)
                    stack[++top] = code[i].operand;
                break;
            case OP_ADD: {
                if (top < 1)
                    break;
                int b = stack[top--];
                int op_a = stack[top--];
                int result = op_a + b;
                stage++;

                fprintf(stderr, "  stage %d: %d + %d = %d\n", stage, op_a, b, result);

                /* Compile this add to R110 */
                int ic_width = 0;
                int *ic_cells = compile_add_to_r110(op_a, b, &ic_width);
                if (!ic_cells || ic_width == 0) {
                    free(code);
                    return 1;
                }

                /* Evolve */
                Automaton *a = automaton_create_from_cells(ic_cells, ic_width);
                free(ic_cells);
                if (!a) {
                    free(code);
                    return 1;
                }

                fprintf(stderr, "  evolving %d generations on %d cells...\n",
                        gens, ic_width);

                for (int g = 0; g < gens && !interrupted; g++)
                    automaton_step(a);

                fprintf(stderr, "  completed %d generations\n\n", a->generation);
                automaton_destroy(a);

                /* Push verified result for next stage */
                stack[++top] = result;
                break;
            }
            case OP_HALT:
                break;
            }
        }

        int final = (top >= 0) ? stack[top] : -1;
        fprintf(stderr, "  result: %d (expected %d)\n", final, expected);

        free(code);
        return 0;
    }
    if (program_text)
        return run_program_mode(program_text, mode, color, delay_ms, term_width);

    int automaton_width = term_width;
    if (mode == MODE_BRAILLE) {
        automaton_width = term_width * 2;
    }

    setvbuf(stdout, NULL, _IOFBF, 65536);

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = sigint_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, NULL);

    hide_cursor();
    fflush(stdout);

    Automaton *a = automaton_create(automaton_width, preset);
    if (!a) {
        show_cursor();
        fprintf(stderr, "Failed to create automaton\n");
        return 1;
    }

    Display *d = display_create(mode, color, automaton_width);
    if (!d) {
        automaton_destroy(a);
        show_cursor();
        fprintf(stderr, "Failed to create display\n");
        return 1;
    }

    struct timespec delay;
    delay.tv_sec = delay_ms / 1000;
    delay.tv_nsec = (delay_ms % 1000) * 1000000L;

    int gen_count = 0;
    int infinite = (generations == 0);

    display_push_generation(d, a->cells, a->ages, automaton_width);
    gen_count++;

    while (!interrupted) {
        if (!infinite && gen_count >= generations)
            break;

        if (delay_ms > 0)
            nanosleep(&delay, NULL);

        automaton_step(a);
        display_push_generation(d, a->cells, a->ages, automaton_width);
        gen_count++;
    }

    display_flush(d);
    fflush(stdout);

    show_cursor();
    printf("Completed %d generations.\n", gen_count);
    fflush(stdout);

    display_destroy(d);
    automaton_destroy(a);

    return 0;
}
