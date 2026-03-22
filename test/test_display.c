#include "../src/automaton.h"
#include "../src/display.h"
#include "tap.h"
#include <string.h>

extern int display_encode_braille(const int cells[8], char out[4]);

int main(void) {
    tap_plan(7);

    // Half-block: test display creation and flush with 2 rows
    {
        Display *d = display_create(MODE_HALFBLOCK, 0, 4);
        tap_ok(d != NULL, "halfblock display created");
        tap_ok(d->buf_capacity == 2, "halfblock buffers 2 rows");
        display_destroy(d);
    }

    // Braille encoding: all dead
    {
        int cells[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        char out[4];
        display_encode_braille(cells, out);
        // U+2800 = 0xE2 0xA0 0x80
        tap_ok((unsigned char)out[0] == 0xE2 && (unsigned char)out[1] == 0xA0 &&
                   (unsigned char)out[2] == 0x80,
               "braille all-dead is U+2800");
    }

    // Braille encoding: all alive
    {
        int cells[8] = {1, 1, 1, 1, 1, 1, 1, 1};
        char out[4];
        display_encode_braille(cells, out);
        // All bits set: 0xFF -> U+28FF = 0xE2 0xA3 0xBF
        tap_ok((unsigned char)out[0] == 0xE2 && (unsigned char)out[1] == 0xA3 &&
                   (unsigned char)out[2] == 0xBF,
               "braille all-alive is U+28FF");
    }

    // Braille encoding: only top-left dot (0,0) -> bit 0 -> U+2801
    {
        int cells[8] = {1, 0, 0, 0, 0, 0, 0, 0};
        char out[4];
        display_encode_braille(cells, out);
        // U+2801 = 0xE2 0xA0 0x81
        tap_ok((unsigned char)out[0] == 0xE2 && (unsigned char)out[1] == 0xA0 &&
                   (unsigned char)out[2] == 0x81,
               "braille single dot (0,0) is U+2801");
    }

    // Braille encoding: only (1,0) -> bit 3 -> U+2808
    {
        int cells[8] = {0, 0, 0, 0, 1, 0, 0, 0};
        char out[4];
        display_encode_braille(cells, out);
        // U+2808 = 0xE2 0xA0 0x88
        tap_ok((unsigned char)out[0] == 0xE2 && (unsigned char)out[1] == 0xA0 &&
                   (unsigned char)out[2] == 0x88,
               "braille single dot (1,0) is U+2808");
    }

    // Braille display creation
    {
        Display *d = display_create(MODE_BRAILLE, 0, 20);
        tap_ok(d != NULL && d->buf_capacity == 4, "braille display buffers 4 rows");
        display_destroy(d);
    }

    return tap_finish();
}
