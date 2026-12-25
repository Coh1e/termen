#include "gui/keyboard.h"
#include <stdio.h>
#include <string.h>

static int failures;

static void check(int key, unsigned mods, int app, const char *expected)
{
    char out[16];
    size_t n = encode_special_key(key, mods, app, out, sizeof out);
    if (n != strlen(expected) || memcmp(out, expected, n)) {
        fprintf(stderr, "key=%d mods=%u app=%d failed (%zu bytes)\n", key, mods, app, n);
        ++failures;
    }
}

int main(void)
{
    const char *normal[] = {"OP","OQ","OR","OS","[15~","[17~","[18~","[19~","[20~","[21~","[23~","[24~"};
    const char *shift[] = {"[1;2P","[1;2Q","[1;2R","[1;2S","[15;2~","[17;2~",
                           "[18;2~","[19;2~","[20;2~","[21;2~","[23;2~","[24;2~"};
    const int keys[] = {SK_PAGE_UP,SK_PAGE_DOWN,SK_END,SK_HOME,SK_LEFT,SK_UP,SK_RIGHT,SK_DOWN,SK_INSERT,SK_DELETE};
    const char *super[] = {"5;9~","6;9~","1;9F","1;9H","1;9D","1;9A","1;9C","1;9B","2;9~","3;9~"};
    char expected[16];
    for (int app = 0; app <= 1; ++app) {
        for (int i = 0; i < 10; ++i) {
            snprintf(expected, sizeof expected, "\033[%s", super[i]);
            check(keys[i], KM_SUPER, app, expected);
        }
        for (int i = 0; i < 12; ++i) {
            snprintf(expected, sizeof expected, "\033%s", normal[i]);
            check(SK_F1 + i, 0, app, expected);
            snprintf(expected, sizeof expected, "\033%s", shift[i]);
            check(SK_F1 + i, KM_SHIFT, app, expected);
            check(SK_F1 + 12 + i, 0, app, expected);
        }
        check(SK_UP, 0, app, app ? "\033OA" : "\033[A");
        check(SK_CENTER, 0, app, app ? "\033OE" : "\033[E");
        check(SK_CENTER, KM_CTRL, app, "\033[1;5E");
        check(SK_HOME, 0, app, app ? "\033OH" : "\033[H");
        check(SK_END, 0, app, app ? "\033OF" : "\033[F");
        check(SK_LEFT, KM_CTRL, app, "\033[1;5D");
        check(SK_TAB, KM_SHIFT, app, "\033[Z");
        check(SK_F1 + 2, 15, app, "\033[1;16R");
        check(SK_NONE, 0, app, "");
    }
    if (encode_special_key(SK_F12, 0, 0, expected, 1)) return 1;
    return failures != 0;
}
