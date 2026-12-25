#pragma once
#include <stdint.h>

/* Modifier bits match the keyboard encoder. Keys use ASCII uppercase letters,
   digits, Insert and F1..F12 virtual key codes, plus two application commands. */
enum { TERMOLE_SHORTCUT_COPY=1, TERMOLE_SHORTCUT_PASTE=2, TERMOLE_SHORTCUT_PRIMARY=4 };
enum { TERMOLE_COMMAND_COPY=1, TERMOLE_COMMAND_PASTE=2 };
typedef struct termole_shortcuts {
    uint8_t assigned[16][128];
    uint8_t replaced;
} termole_shortcuts;

static inline unsigned termole_shortcut(const termole_shortcuts *keys,unsigned key,unsigned mods)
{
    if (key>=128 || mods>=16) return 0;
    unsigned action=keys->assigned[mods][key];
    if (!(keys->replaced & TERMOLE_SHORTCUT_COPY) &&
        ((key=='C' && mods==5) || (key==TERMOLE_COMMAND_COPY && !mods)))
        action|=TERMOLE_SHORTCUT_COPY;
    if (!(keys->replaced & TERMOLE_SHORTCUT_PASTE) &&
        ((key=='V' && mods==5) || (key==TERMOLE_COMMAND_PASTE && !mods)))
        action|=TERMOLE_SHORTCUT_PASTE;
    if (!action && !(keys->replaced & TERMOLE_SHORTCUT_PRIMARY) && key==45 && mods==1)
        action=TERMOLE_SHORTCUT_PRIMARY;
    return action;
}
