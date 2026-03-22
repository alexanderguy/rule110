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

    /* Add implicit halt if not present */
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

static int run_program_mode(const char *program_text, DisplayMode mode, int color, int delay_ms,
                            int term_width) {
    Instruction *code = NULL;
    int code_len = 0;
    if (parse_program(program_text, &code, &code_len) != 0)
        return 1;

    /* Run stack VM directly for verification */
    StackVM *vm = stack_vm_create(code, code_len);
    stack_vm_run(vm);
    int direct_result = (vm->stack_top >= 0) ? vm->stack[vm->stack_top] : -1;
    stack_vm_destroy(vm);

    /* Compile to CTS */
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

    /* Visualize CTS execution: each step is rendered as one generation */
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

    /* Check convergence every 2-tag cycle (2N CTS steps) */
    int cycle_len = 2 * cr->tag_alphabet_size;

    /* Render initial state */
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

        /* Detect convergence: check if all active symbols have been consumed */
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

static int run_r110_mode(const char *program_text, DisplayMode mode, int color, int delay_ms,
                         int generations) {
    Instruction *code = NULL;
    int code_len = 0;
    if (parse_program(program_text, &code, &code_len) != 0)
        return 1;

    CompileResult *cr = compile_to_cts(code, code_len);
    if (!cr) {
        fprintf(stderr, "Error: program must contain a push/push/add sequence\n");
        free(code);
        return 1;
    }

    R110Encoding *enc = encode_cts_to_r110(cr->cts);
    if (!enc) {
        fprintf(stderr, "R110 encoding failed\n");
        r110_encoding_destroy(enc);
        compile_result_destroy(cr);
        free(code);
        return 1;
    }

    Automaton *a = automaton_create_from_cells(enc->cells, enc->width);
    if (!a) {
        fprintf(stderr, "Failed to create automaton\n");
        r110_encoding_destroy(enc);
        compile_result_destroy(cr);
        free(code);
        return 1;
    }

    Display *d = display_create(mode, color, enc->width);
    if (!d) {
        fprintf(stderr, "Failed to create display\n");
        automaton_destroy(a);
        r110_encoding_destroy(enc);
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

    int gen_count = 0;
    /* Default: show one ether period (7 generations) to demonstrate
     * the glider structure, then stop and print the result.
     * Use -g N to run longer. */
    int max_gen = (generations == 0) ? 7 : generations;

    display_push_generation(d, a->cells, a->ages, enc->width);
    gen_count++;

    while (!interrupted && gen_count < max_gen) {
        if (delay_ms > 0)
            nanosleep(&delay, NULL);
        automaton_step(a);
        display_push_generation(d, a->cells, a->ages, enc->width);
        gen_count++;
    }

    display_flush(d);
    fflush(stdout);
    show_cursor();
    fprintf(stderr, "R110: %d generations on %d-cell tape\n", gen_count, enc->width);

    /* Decode R110 tape back to verify the round-trip encoding */
    int r110_decoded = decode_r110_encoding(enc, cr->tag_alphabet_size,
                                             cr->tag_result_symbol);

    /* The R110 tape encodes the INITIAL CTS state (before computation).
     * Run the CTS to completion to get the computed result. */
    cts_run(cr->cts, cr->max_cts_steps);
    int cts_result = decode_cts_result(cr);

    /* Also run the stack VM directly for comparison */
    StackVM *verify_vm = stack_vm_create(code, code_len);
    stack_vm_run(verify_vm);
    int expected = (verify_vm->stack_top >= 0) ? verify_vm->stack[verify_vm->stack_top] : -1;
    stack_vm_destroy(verify_vm);

    fprintf(stderr, "Stack VM result: %d\n", expected);
    fprintf(stderr, "CTS result: %d\n", cts_result);
    fprintf(stderr, "R110 tape encodes initial CTS state (decoded: %d result symbols)\n",
            r110_decoded);

    if (cts_result == expected)
        fprintf(stderr, "VERIFIED: computation chain gives %d\n", expected);
    else
        fprintf(stderr, "MISMATCH: CTS=%d, stack VM=%d\n", cts_result, expected);

    display_destroy(d);
    automaton_destroy(a);
    r110_encoding_destroy(enc);
    compile_result_destroy(cr);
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
    int width_override = 0;
    const char *program_text = NULL;
    int r110_mode = 0;

    int opt;
    while ((opt = getopt(argc, argv, "w:g:d:p:m:e:r:ch")) != -1) {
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
        return run_r110_mode(program_text, mode, color, delay_ms, generations);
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
