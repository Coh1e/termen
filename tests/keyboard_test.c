#include "gui/keyboard.h"
#include <stdio.h>
#include <string.h>

static int failures;

static void check(int key, unsigned mods, int app, const char *expected)
{
    char out[16];
    size_t n = encode_special_key(key, mods, (termole_modes){.application_cursor = app}, 0, out, sizeof out);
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
    if (encode_special_key(SK_F12, 0, (termole_modes){0}, 0, expected, 1)) return 1;
    termole_modes modes = {.application_keypad = 1, .num_lock_override = 1};
    char out[24];
    for (int k = SK_KP_0; k <= SK_KP_ENTER; ++k) {
        snprintf(expected, sizeof expected, "\033O%c", "pqrstuvwxyjklmnoM"[k-SK_KP_0]);
        if (encode_special_key(k, 0, modes, 0, out, sizeof out) != 3 ||
            memcmp(expected, out, 3)) ++failures;
        if (k != SK_KP_ENTER && encode_special_key(k, 0, modes, 1, out, sizeof out)) ++failures;
    }
    if (encode_special_key(SK_KP_DIVIDE, 7, modes, 0, out, sizeof out) != 4 ||
        memcmp(out, "\033O8o", 4)) ++failures;
    modes.num_lock_override = 0;
    if (encode_special_key(SK_KP_ENTER, 0, modes, 1, out, sizeof out) != 3 ||
        memcmp(out, "\033OM", 3)) ++failures;
    check(SK_ENTER, 0, 0, "\r");
    check(SK_BACKSPACE, KM_CTRL, 0, "\b");
    check(SK_BACKSPACE, KM_CTRL | KM_ALT, 0, "\033\b");
    check(SK_KP_0 + 2, 0, 0, "");
    for (int level = 1; level <= 2; ++level) {
        modes.modify_other_keys = level;
        for (int bits = 0; bits < 16; ++bits) {
            if (!bits) strcpy(expected, "\t");
            else if (level == 1 && bits == 1) strcpy(expected, "\033[Z");
            else if (level == 1 && bits == 2) strcpy(expected, "\033\t");
            else snprintf(expected, sizeof expected, "\033[27;%d;9~", bits+1);
            size_t n = encode_special_key(SK_TAB, bits, modes, 0, out, sizeof out);
            if (n != strlen(expected) || memcmp(out, expected, n)) ++failures;
        }
    }
    const struct { uint32_t cp; unsigned mods; const char *expected; } texts[] = {
        {'a', KM_CTRL, "\033[27;5;97~"}, {'A', KM_SHIFT, "\033[27;2;65~"},
        {'!', KM_SHIFT, ""}, {0xd6, KM_SHIFT, ""}, {'!', KM_ALT|KM_SHIFT, "\033[27;4;33~"},
        {'a', KM_SUPER, "\033[27;9;97~"}, {0x1f642, KM_CTRL, "\033[27;5;128578~"}
    };
    for (size_t i = 0; i < sizeof texts/sizeof texts[0]; ++i) {
        size_t n = encode_modified_text(texts[i].cp, texts[i].mods, modes, out, sizeof out);
        if (n != strlen(texts[i].expected) || memcmp(out, texts[i].expected, n)) ++failures;
    }
    if (encode_modified_text('a', KM_CTRL, modes, out, 1)) ++failures;
    const struct { unsigned active, text, mods, flags; enum key_action action; const char *expected; } kitty[] = {
        {'a','a',4,31,KEY_PRESS,"\033[97;5u"}, {'a','A',5,31,KEY_REPEAT,"\033[97:65;6:2u"},
        {'a','A',1,31,KEY_PRESS,"\033[97:65;2;65u"}, {'a','A',1,31,KEY_RELEASE,"\033[97:65;2:3u"},
        {'a','a',0,31,KEY_PRESS,"\033[97;;97u"}, {1092,1092,0,31,KEY_PRESS,"\033[1092::97;;1092u"},
        {1092,1060,1,31,KEY_PRESS,"\033[1092:1060:97;2;1060u"},
        {128578,128578,0,31,KEY_PRESS,"\033[128578::97;;128578u"},
        {'a','a',4,3,KEY_PRESS,"\033[97;5u"}, {'a','a',4,3,KEY_REPEAT,"\033[97;5:2u"},
        {'a','a',4,3,KEY_RELEASE,"\033[97;5:3u"}, {'a','a',0,11,KEY_PRESS,"\033[97u"},
        {'a','a',0,1,KEY_PRESS,""}, {'a','a',4,1,KEY_RELEASE,""}, {0xd800,'a',4,31,KEY_PRESS,""}
    };
    for (size_t i = 0; i < sizeof kitty/sizeof kitty[0]; ++i) {
        size_t n = encode_kitty_text(kitty[i].active, 'a', kitty[i].text, kitty[i].mods,
                                     kitty[i].flags, kitty[i].action, out, sizeof out);
        if (n != strlen(kitty[i].expected) || memcmp(out, kitty[i].expected, n)) ++failures;
    }
    return failures != 0;
}
