#include "display.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void age_to_color(int age, int *r, int *g, int *b) {
    if (age <= 0) {
        *r = *g = *b = 0;
        return;
    }
    if (age == 1) {
        *r = 180;
        *g = 255;
        *b = 255;
    } else if (age <= 3) {
        *r = 50;
        *g = 220;
        *b = 50;
    } else if (age <= 7) {
        *r = 230;
        *g = 200;
        *b = 50;
    } else {
        *r = 160;
        *g = 80;
        *b = 180;
    }
}

static void emit_color_fg(int age) {
    int r, g, b;
    age_to_color(age, &r, &g, &b);
    printf("\033[38;2;%d;%d;%dm", r, g, b);
}

static void emit_color_bg(int age) {
    int r, g, b;
    age_to_color(age, &r, &g, &b);
    printf("\033[48;2;%d;%d;%dm", r, g, b);
}

static void emit_reset(void) { printf("\033[0m"); }

static void render_simple(const int *cells, const int *ages, int width, int color) {
    for (int i = 0; i < width; i++) {
        if (cells[i]) {
            if (color)
                emit_color_fg(ages[i]);
            printf("\xe2\x96\x88"); // U+2588 FULL BLOCK
        } else {
            if (color)
                emit_reset();
            printf(" ");
        }
    }
    if (color)
        emit_reset();
    printf("\n");
}

static void render_halfblock(const int *top_cells, const int *top_ages, const int *bot_cells,
                             const int *bot_ages, int width, int color) {
    for (int i = 0; i < width; i++) {
        int t = top_cells[i];
        int b = bot_cells[i];
        if (t && b) {
            if (color) {
                emit_color_fg(top_ages[i]);
                emit_color_bg(bot_ages[i]);
            }
            printf("\xe2\x96\x80"); // U+2580 UPPER HALF BLOCK
        } else if (t && !b) {
            if (color)
                emit_color_fg(top_ages[i]);
            printf("\xe2\x96\x80"); // U+2580 UPPER HALF BLOCK
        } else if (!t && b) {
            if (color)
                emit_color_fg(bot_ages[i]);
            printf("\xe2\x96\x84"); // U+2584 LOWER HALF BLOCK
        } else {
            if (color)
                emit_reset();
            printf(" ");
        }
        if (color)
            emit_reset();
    }
    printf("\n");
}

static void encode_braille(const int cells[8], char out[4]) {
    // cells layout: [col0row0, col0row1, col0row2, col0row3, col1row0, col1row1, col1row2,
    // col1row3] Bit mapping: (0,0)->bit0  (1,0)->bit3 (0,1)->bit1  (1,1)->bit4 (0,2)->bit2
    // (1,2)->bit5 (0,3)->bit6  (1,3)->bit7
    int bits = 0;
    bits |= cells[0] << 0; // (0,0) -> bit 0
    bits |= cells[1] << 1; // (0,1) -> bit 1
    bits |= cells[2] << 2; // (0,2) -> bit 2
    bits |= cells[3] << 6; // (0,3) -> bit 6
    bits |= cells[4] << 3; // (1,0) -> bit 3
    bits |= cells[5] << 4; // (1,1) -> bit 4
    bits |= cells[6] << 5; // (1,2) -> bit 5
    bits |= cells[7] << 7; // (1,3) -> bit 7

    int codepoint = 0x2800 + bits;
    out[0] = (char)(0xE0 | ((codepoint >> 12) & 0x0F));
    out[1] = (char)(0x80 | ((codepoint >> 6) & 0x3F));
    out[2] = (char)(0x80 | (codepoint & 0x3F));
    out[3] = '\0';
}

static int max_age_in_block(const int cells[8], const int ages[8]) {
    int max = 0;
    for (int i = 0; i < 8; i++) {
        if (cells[i] && ages[i] > max)
            max = ages[i];
    }
    return max;
}

static int any_alive_in_block(const int cells[8]) {
    for (int i = 0; i < 8; i++) {
        if (cells[i])
            return 1;
    }
    return 0;
}

static void render_braille(const int **row_cells, const int **row_ages, int num_rows, int width,
                           int color) {
    // width is the automaton width (terminal_columns * 2)
    int term_cols = width / 2;

    for (int col = 0; col < term_cols; col++) {
        int cells[8] = {0};
        int ages[8] = {0};

        for (int row = 0; row < 4 && row < num_rows; row++) {
            int c0 = col * 2;
            int c1 = col * 2 + 1;
            cells[row] = (c0 < width) ? row_cells[row][c0] : 0;
            cells[row + 4] = (c1 < width) ? row_cells[row][c1] : 0;
            ages[row] = (c0 < width) ? row_ages[row][c0] : 0;
            ages[row + 4] = (c1 < width) ? row_ages[row][c1] : 0;
        }

        if (color) {
            if (any_alive_in_block(cells)) {
                emit_color_fg(max_age_in_block(cells, ages));
            } else {
                emit_reset();
            }
        }

        char utf8[4];
        encode_braille(cells, utf8);
        printf("%s", utf8);
    }
    if (color)
        emit_reset();
    printf("\n");
}

Display *display_create(DisplayMode mode, int color, int width) {
    Display *d = malloc(sizeof(Display));
    if (!d)
        return NULL;

    d->mode = mode;
    d->color = color;
    d->width = width;
    d->buf_rows = 0;

    int capacity;
    switch (mode) {
    case MODE_HALFBLOCK:
        capacity = 2;
        break;
    case MODE_BRAILLE:
        capacity = 4;
        break;
    default:
        capacity = 1;
        break;
    }
    d->buf_capacity = capacity;
    d->buf_cells = calloc((size_t)(capacity * width), sizeof(int));
    d->buf_ages = calloc((size_t)(capacity * width), sizeof(int));

    if (!d->buf_cells || !d->buf_ages) {
        free(d->buf_cells);
        free(d->buf_ages);
        free(d);
        return NULL;
    }

    return d;
}

void display_push_generation(Display *d, const int *cells, const int *ages, int width) {
    int row = d->buf_rows;
    memcpy(d->buf_cells + row * d->width, cells, (size_t)width * sizeof(int));
    memcpy(d->buf_ages + row * d->width, ages, (size_t)width * sizeof(int));
    d->buf_rows++;

    if (d->buf_rows >= d->buf_capacity) {
        display_flush(d);
    }
}

void display_flush(Display *d) {
    if (d->buf_rows == 0)
        return;

    switch (d->mode) {
    case MODE_SIMPLE:
        for (int r = 0; r < d->buf_rows; r++) {
            render_simple(d->buf_cells + r * d->width, d->buf_ages + r * d->width, d->width,
                          d->color);
        }
        break;
    case MODE_HALFBLOCK: {
        int *top_cells = d->buf_cells;
        int *top_ages = d->buf_ages;
        int *bot_cells;
        int *bot_ages;

        if (d->buf_rows >= 2) {
            bot_cells = d->buf_cells + d->width;
            bot_ages = d->buf_ages + d->width;
        } else {
            bot_cells = calloc((size_t)d->width, sizeof(int));
            bot_ages = calloc((size_t)d->width, sizeof(int));
        }

        render_halfblock(top_cells, top_ages, bot_cells, bot_ages, d->width, d->color);

        if (d->buf_rows < 2) {
            free(bot_cells);
            free(bot_ages);
        }
        break;
    }
    case MODE_BRAILLE: {
        const int *row_cells[4];
        const int *row_ages[4];
        int zero_row_cells_allocated = 0;
        int *zero_row = NULL;
        int *zero_ages = NULL;

        for (int r = 0; r < 4; r++) {
            if (r < d->buf_rows) {
                row_cells[r] = d->buf_cells + r * d->width;
                row_ages[r] = d->buf_ages + r * d->width;
            } else {
                if (!zero_row_cells_allocated) {
                    zero_row = calloc((size_t)d->width, sizeof(int));
                    zero_ages = calloc((size_t)d->width, sizeof(int));
                    zero_row_cells_allocated = 1;
                }
                row_cells[r] = zero_row;
                row_ages[r] = zero_ages;
            }
        }

        render_braille(row_cells, row_ages, d->buf_rows, d->width, d->color);

        if (zero_row_cells_allocated) {
            free(zero_row);
            free(zero_ages);
        }
        break;
    }
    }

    d->buf_rows = 0;
    fflush(stdout);
}

void display_destroy(Display *d) {
    if (!d)
        return;
    free(d->buf_cells);
    free(d->buf_ages);
    free(d);
}

int display_encode_braille(const int cells[8], char out[4]) {
    encode_braille(cells, out);
    return 0;
}
