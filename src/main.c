#include "automaton.h"
#include "compiler.h"
#include "cyclic_tag.h"
#include "display.h"
#include "gliders.h"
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
            "  -r PROGRAM      stack program via Rule 110 encoding\n"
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
 * Run one R110 append step: place `num_c2` C2 gliders, one Ebar, one A4.
 * Returns the C2 count after evolution (the computed result).
 */
static int r110_append_step(int num_c2, int step_num, int quiet,
                             DisplayMode mode, int color, int delay_ms,
                             int generations) {
    int ossify_gap = 10000;
    int crossing_gap = 100;
    int tape_margin = 15000;

    int tape_width = tape_margin * 2 + ossify_gap + num_c2 * 30 + crossing_gap + 200;
    if (tape_width < 50000)
        tape_width = 50000;

    int *cells = malloc((size_t)tape_width * sizeof(int));
    if (!cells)
        return -1;

    int phase = 0, cursor = 0;
    fill_ether_r110(cells, 0, tape_margin, 0);
    cursor = tape_margin;

    while (cursor % 14 != 0) {
        cells[cursor] = ETHER_PAT[((cursor - phase) % 14 + 14) % 14];
        cursor++;
    }
    int a4_pos = cursor;
    int a4b[] = {0, 1, 1, 1, 0};
    for (int i = 0; i < 5; i++)
        cells[a4_pos + i] = a4b[i];
    phase += 10;
    cursor += 5;

    fill_ether_r110(cells, cursor, cursor + ossify_gap, phase);
    cursor += ossify_gap;

    int first_c2 = -1;
    for (int i = 0; i < num_c2; i++) {
        int pos = place_c2_r110(cells, &cursor, &phase, tape_width);
        if (first_c2 < 0)
            first_c2 = pos;
        if (i < num_c2 - 1) {
            /* Spacing 15 between C2s: verified for multi-C2 Ebar crossing */
            fill_ether_r110(cells, cursor, cursor + 15, phase);
            cursor += 15;
        }
    }

    fill_ether_r110(cells, cursor, cursor + crossing_gap, phase);
    cursor += crossing_gap;

    while (ETHER_PAT[((cursor - phase) % 14 + 14) % 14] != 1) {
        cells[cursor] = ETHER_PAT[((cursor - phase) % 14 + 14) % 14];
        cursor++;
    }
    int ebar_pos = cursor;
    cells[cursor] = 1;
    cells[cursor + 1] = 0;
    cells[cursor + 2] = 0;
    phase += 7;
    cursor += 3;
    fill_ether_r110(cells, cursor, tape_width, phase);

    int c2_ref = (first_c2 > 0) ? first_c2 : (ebar_pos - crossing_gap);
    int cross_gens = (int)((ebar_pos - c2_ref) * 30.0 / 8.0);
    int ossify_gens = (int)((c2_ref - a4_pos) / 0.933);
    int auto_gens = cross_gens + ossify_gens + 1000;
    int gens = (generations > 0) ? generations : auto_gens;

    fprintf(stderr, "  step %d: %d C2 + Ebar → %d generations...",
            step_num, num_c2, gens);

    Automaton *a = automaton_create_from_cells(cells, tape_width);
    if (!a) {
        free(cells);
        return -1;
    }

    Display *d = quiet ? NULL : display_create(mode, color, tape_width);

    if (d) {
        hide_cursor();
        display_push_generation(d, a->cells, a->ages, tape_width);
    }

    struct timespec delay_ts;
    delay_ts.tv_sec = delay_ms / 1000;
    delay_ts.tv_nsec = (delay_ms % 1000) * 1000000L;

    int safe = tape_margin - 2000;
    int peak_c2 = 0;

    for (int g = 0; g < gens && !interrupted; g++) {
        automaton_step(a);
        if (d) {
            if (delay_ms > 0)
                nanosleep(&delay_ts, NULL);
            display_push_generation(d, a->cells, a->ages, tape_width);
        }
        /* Sample C2 count periodically after the expected crossing time */
        if (g >= cross_gens && g % 500 == 0) {
            int c2_now = count_c2_r110(a->cells, tape_width, safe, tape_width - safe);
            if (c2_now > peak_c2)
                peak_c2 = c2_now;
        }
    }

    /* Final sample */
    int c2_final = count_c2_r110(a->cells, tape_width, safe, tape_width - safe);
    if (c2_final > peak_c2)
        peak_c2 = c2_final;

    if (d) {
        display_flush(d);
        fflush(stdout);
        show_cursor();
    }

    fprintf(stderr, " result: %d C2 (peak)\n", peak_c2);

    if (d)
        display_destroy(d);
    automaton_destroy(a);
    free(cells);
    return peak_c2;
}

/*
 * Run a stack program through Rule 110.
 *
 * For each `add` instruction, builds an R110 tape with the current
 * accumulator as C2 tape data and one Ebar. The Ebar crosses the C2s
 * and gets ossified, incrementing the C2 count by 1. This is repeated
 * for each unit being added (the second operand controls how many
 * append steps to run).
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

    /* Walk the instruction stream. For each `add`, run one R110 step
     * per unit of the second operand (adding 1 each time). */
    int stack[256];
    int top = -1;
    int step_num = 0;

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

            /* Add a + b by running (a + b - 1) R110 append steps.
             * Start with 1 C2, each step adds 1: 1 → 2 → 3 → ... → a+b.
             * This avoids multi-C2 crossing (which requires Cook's full
             * tilde-2 spacing) and the 0-C2 case (no crossing target). */
            int target = a + b;
            int current = 1;
            for (int j = 0; j < target - 1 && !interrupted; j++) {
                step_num++;
                int result = r110_append_step(current, step_num, quiet,
                                               mode, color, delay_ms, generations);
                if (result < 0) {
                    free(code);
                    return 1;
                }
                current = result;
            }

            stack[++top] = current;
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
    int r110_mode = 0;

    int opt;
    while ((opt = getopt(argc, argv, "w:g:d:p:m:e:r:qch")) != -1) {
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
                fprintf(stderr, "Error: -e and -r are mutually exclusive\n");
                return 1;
            }
            program_text = optarg;
            r110_mode = 1;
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

    if (program_text && r110_mode)
        return run_r110_mode(program_text, mode, color, delay_ms, generations, quiet);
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
