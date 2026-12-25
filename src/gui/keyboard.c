#include "keyboard.h"
#include <stdio.h>
#include <string.h>

size_t encode_special_key(int key, unsigned mods, termole_modes modes, int num_lock,
                          char *out, size_t capacity)
{
    if (!out || mods > 15 || key <= SK_NONE || key > SK_KP_EQUAL) return 0;
    char seq[16];
    int n = 0;
    if (key >= SK_KP_0) {
        if (modes.application_keypad && !(num_lock && modes.num_lock_override)) {
            char suffix = "pqrstuvwxyjklmnoMX"[key - SK_KP_0];
            if (mods) n = snprintf(seq, sizeof seq, "\033O%u%c", mods + 1, suffix);
            else n = snprintf(seq, sizeof seq, "\033O%c", suffix);
            if (n <= 0 || (size_t)n > capacity) return 0;
            memcpy(out, seq, (size_t)n);
            return (size_t)n;
        }
        if (key != SK_KP_ENTER) return 0; /* retain layout-specific text */
        key = SK_ENTER;
    }
    if (key > SK_F12) {
        key -= 12;
        mods |= KM_SHIFT;
    }
    if (key >= SK_TAB && key <= SK_ESCAPE) {
        int extended = modes.modify_other_keys == 2;
        if (key == SK_BACKSPACE && (!mods || !extended || mods == KM_CTRL)) {
            if (mods & KM_ALT) seq[n++] = '\033';
            seq[n++] = (modes.backspace_bs != 0) != ((mods & KM_CTRL) != 0) ? '\b' : '\177';
        } else if (key == SK_TAB && mods == KM_SHIFT && !extended) {
            memcpy(seq, "\033[Z", 3);
            n = 3;
        } else if (!mods || (mods == KM_ALT && (!extended || key == SK_ESCAPE))) {
            if (mods) seq[n++] = '\033';
            seq[n++] = "\t\r\177\033"[key - SK_TAB];
        } else {
            unsigned symbol = (unsigned[]){9, 13, (mods & KM_CTRL) ? 8u : 127u, 27}[key - SK_TAB];
            n = snprintf(seq, sizeof seq, "\033[27;%u;%u~", mods + 1, symbol);
        }
    } else {
        unsigned number = 1;
        char suffix = '~';
        int ss3 = modes.application_cursor;
        if (key <= SK_HOME) suffix = "ABCDEFH"[key - SK_UP];
        else if (key <= SK_PAGE_DOWN) number = (unsigned[]){2,3,5,6}[key - SK_INSERT];
        else if (key < SK_F1 + 4) {
            ss3 = 1;
            suffix = "PQRS"[key - SK_F1];
        } else {
            number = (unsigned[]){15,17,18,19,20,21,23,24}[key - SK_F1 - 4];
        }
        if (mods) n = snprintf(seq, sizeof seq, "\033[%u;%u%c", number, mods + 1, suffix);
        else if (suffix == '~') n = snprintf(seq, sizeof seq, "\033[%u~", number);
        else n = snprintf(seq, sizeof seq, "\033%c%c", ss3 ? 'O' : '[', suffix);
    }
    if (n <= 0 || (size_t)n >= sizeof seq || (size_t)n > capacity) return 0;
    memcpy(out, seq, (size_t)n);
    return (size_t)n;
}

static int printable(uint32_t cp)
{
    return cp >= 32 && !(cp >= 127 && cp <= 159) && cp <= 0x10ffff &&
           !(cp >= 0xd800 && cp <= 0xdfff);
}

size_t encode_kitty_text(uint32_t active, uint32_t base, uint32_t text, unsigned mods,
                         unsigned flags, enum key_action action, char *out, size_t capacity)
{
    const unsigned shortcut = mods & (KM_CTRL | KM_ALT | KM_SUPER);
    if (!out || !flags || mods > 255 || !printable(active) ||
        (!(flags & KITTY_ALL) && !shortcut) ||
        (action == KEY_RELEASE && !(flags & KITTY_EVENTS))) return 0;

    char seq[64];
    int n = snprintf(seq, sizeof seq, "\033[%u", (unsigned)active);
    if (flags & KITTY_ALTERNATES) {
        int shifted = (mods & KM_SHIFT) && text != active && printable(text);
        if (shifted) n += sprintf(seq + n, ":%u", (unsigned)text);
        if (base != active && printable(base))
            n += sprintf(seq + n, "%s%u", shifted ? ":" : "::", (unsigned)base);
    }
    int event = (flags & KITTY_EVENTS) && action != KEY_PRESS;
    int associated = (flags & KITTY_TEXT) && !shortcut && action != KEY_RELEASE && printable(text);
    if (mods || event) n += sprintf(seq + n, ";%u", mods + 1);
    else if (associated) seq[n++] = ';';
    if (event) n += sprintf(seq + n, ":%d", action);
    if (associated) n += sprintf(seq + n, ";%u", (unsigned)text);
    seq[n++] = 'u';
    if ((size_t)n > capacity) return 0;
    memcpy(out, seq, (size_t)n);
    return (size_t)n;
}

size_t encode_modified_text(uint32_t cp, unsigned mods, termole_modes modes,
                            char *out, size_t capacity)
{
    if (!out || modes.kitty_flags || !mods || mods > 15 || modes.modify_other_keys != 2 || cp < 32 ||
        cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) return 0;
    if (mods == KM_SHIFT && !(cp >= 'A' && cp <= 'Z') && !(cp >= 'a' && cp <= 'z')) return 0;
    char seq[24];
    int n = snprintf(seq, sizeof seq, "\033[27;%u;%u~", mods + 1, (unsigned)cp);
    if (n <= 0 || (size_t)n > capacity) return 0;
    memcpy(out, seq, (size_t)n);
    return (size_t)n;
}
