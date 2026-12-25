#include "keyboard.h"
#include <stdio.h>
#include <string.h>

size_t encode_special_key(int key, unsigned mods, int application_cursor, char *out, size_t capacity)
{
    if (!out || mods > 15 || key <= SK_NONE || key > SK_F24) return 0;
    char seq[16];
    int n = 0;
    if (key > SK_F12) {
        key -= 12;
        mods |= KM_SHIFT;
    }
    if (key >= SK_TAB && key <= SK_ESCAPE) {
        if (mods & KM_ALT) seq[n++] = '\033';
        if (key == SK_TAB && (mods & KM_SHIFT)) {
            memcpy(seq + n, "\033[Z", 3);
            n += 3;
        } else {
            seq[n++] = "\t\r\177\033"[key - SK_TAB];
        }
    } else {
        unsigned number = 1;
        char suffix = '~';
        int ss3 = application_cursor;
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
