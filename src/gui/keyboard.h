#pragma once
#include <stddef.h>
#include <termole/core.h>

/* ToUnicodeEx can return a dead key, a UTF-16 pair, or several characters.
   A modified key event carries exactly one Unicode scalar. */
static inline uint32_t layout_scalar(const uint16_t *units,int count)
{
    if (count==1 && (units[0]<0xd800 || units[0]>0xdfff)) return units[0];
    if (count==2 && units[0]>=0xd800 && units[0]<=0xdbff &&
        units[1]>=0xdc00 && units[1]<=0xdfff)
        return 0x10000u+((units[0]-0xd800u)<<10)+(units[1]-0xdc00u);
    return 0;
}

enum special_key {
    SK_NONE, SK_UP, SK_DOWN, SK_RIGHT, SK_LEFT, SK_CENTER, SK_END, SK_HOME,
    SK_INSERT, SK_DELETE, SK_PAGE_UP, SK_PAGE_DOWN,
    SK_TAB, SK_ENTER, SK_BACKSPACE, SK_ESCAPE,
    SK_F1, SK_F12 = SK_F1 + 11, SK_F24 = SK_F1 + 23,
    SK_KP_0, SK_KP_9 = SK_KP_0 + 9, SK_KP_MULTIPLY, SK_KP_ADD, SK_KP_SEPARATOR,
    SK_KP_SUBTRACT, SK_KP_DECIMAL, SK_KP_DIVIDE, SK_KP_ENTER, SK_KP_EQUAL,
    SK_KP_LEFT, SK_KP_RIGHT, SK_KP_UP, SK_KP_DOWN, SK_KP_PAGE_UP, SK_KP_PAGE_DOWN,
    SK_KP_HOME, SK_KP_END, SK_KP_INSERT, SK_KP_DELETE, SK_KP_BEGIN,
    SK_CAPS, SK_SCROLL, SK_NUM, SK_PRINT, SK_PAUSE, SK_MENU,
    SK_MUTE, SK_VOLUME_DOWN, SK_VOLUME_UP, SK_NEXT, SK_PREVIOUS, SK_STOP, SK_PLAY_PAUSE,
    SK_LSHIFT, SK_LCTRL, SK_LALT, SK_LSUPER, SK_RSHIFT, SK_RCTRL, SK_RALT, SK_RSUPER
};

enum key_modifier { KM_SHIFT = 1, KM_ALT = 2, KM_CTRL = 4, KM_SUPER = 8 };

enum key_action { KEY_PRESS = 1, KEY_REPEAT, KEY_RELEASE };
enum kitty_flag { KITTY_DISAMBIGUATE = 1, KITTY_EVENTS = 2, KITTY_ALTERNATES = 4,
                  KITTY_ALL = 8, KITTY_TEXT = 16 };
size_t encode_kitty_key(int key, unsigned mods, uint32_t text, unsigned flags,
                        enum key_action action, char *out, size_t capacity);
size_t encode_kitty_text(uint32_t active, uint32_t base, uint32_t text, unsigned mods,
                         unsigned flags, enum key_action action, char *out, size_t capacity);

/* Returns zero for text keys or insufficient capacity. */
size_t encode_special_key(int key, unsigned mods, termole_modes modes, int num_lock,
                          char *out, size_t capacity);
size_t encode_modified_text(uint32_t cp, unsigned mods, termole_modes modes,
                            char *out, size_t capacity);
/* Only a single printable scalar can become a modified key. Input and
   output may overlap. Zero leaves the original commit untouched. */
size_t encode_modified_utf8(const char *text,size_t length,unsigned mods,termole_modes modes,
                            char *out,size_t capacity);
