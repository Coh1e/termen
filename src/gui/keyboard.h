#pragma once
#include <stddef.h>

enum special_key {
    SK_NONE, SK_UP, SK_DOWN, SK_RIGHT, SK_LEFT, SK_CENTER, SK_END, SK_HOME,
    SK_INSERT, SK_DELETE, SK_PAGE_UP, SK_PAGE_DOWN,
    SK_TAB, SK_ENTER, SK_BACKSPACE, SK_ESCAPE,
    SK_F1, SK_F12 = SK_F1 + 11, SK_F24 = SK_F1 + 23
};

enum key_modifier { KM_SHIFT = 1, KM_ALT = 2, KM_CTRL = 4, KM_SUPER = 8 };

/* Returns zero for text keys or insufficient capacity. */
size_t encode_special_key(int key, unsigned mods, int application_cursor, char *out, size_t capacity);
