#pragma once
#include <stddef.h>
#include <termole/core.h>

enum special_key {
    SK_NONE, SK_UP, SK_DOWN, SK_RIGHT, SK_LEFT, SK_CENTER, SK_END, SK_HOME,
    SK_INSERT, SK_DELETE, SK_PAGE_UP, SK_PAGE_DOWN,
    SK_TAB, SK_ENTER, SK_BACKSPACE, SK_ESCAPE,
    SK_F1, SK_F12 = SK_F1 + 11, SK_F24 = SK_F1 + 23,
    SK_KP_0, SK_KP_9 = SK_KP_0 + 9, SK_KP_MULTIPLY, SK_KP_ADD, SK_KP_SEPARATOR,
    SK_KP_SUBTRACT, SK_KP_DECIMAL, SK_KP_DIVIDE, SK_KP_ENTER, SK_KP_EQUAL
};

enum key_modifier { KM_SHIFT = 1, KM_ALT = 2, KM_CTRL = 4, KM_SUPER = 8 };

enum key_action { KEY_PRESS = 1, KEY_REPEAT, KEY_RELEASE };
enum kitty_flag { KITTY_DISAMBIGUATE = 1, KITTY_EVENTS = 2, KITTY_ALTERNATES = 4,
                  KITTY_ALL = 8, KITTY_TEXT = 16 };
size_t encode_kitty_text(uint32_t active, uint32_t base, uint32_t text, unsigned mods,
                         unsigned flags, enum key_action action, char *out, size_t capacity);

/* Returns zero for text keys or insufficient capacity. */
size_t encode_special_key(int key, unsigned mods, termole_modes modes, int num_lock,
                          char *out, size_t capacity);
size_t encode_modified_text(uint32_t cp, unsigned mods, termole_modes modes,
                            char *out, size_t capacity);
