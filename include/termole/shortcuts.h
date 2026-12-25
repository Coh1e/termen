#pragma once
#include <stdint.h>

/* Modifier bits match the keyboard encoder. Ordinary keys use virtual key
   codes, keypad navigation and application commands occupy separate ranges. */
enum { TERMOLE_SHORTCUT_COPY=1, TERMOLE_SHORTCUT_PASTE=2, TERMOLE_SHORTCUT_PRIMARY=4 };
enum config_action {
    ACTION_NONE=0, ACTION_THEME_TOGGLE=8, ACTION_THEME_DARK=16, ACTION_THEME_LIGHT=32,
    ACTION_NOOP=64, ACTION_QUIT=128, ACTION_RELOAD=256
};
enum { TERMOLE_KEYPAD_BASE=256, TERMOLE_COMMAND_BASE=304, TERMOLE_SHORTCUT_COUNT=357,
       TERMOLE_COMMAND_COPY=TERMOLE_COMMAND_BASE+36, TERMOLE_COMMAND_PASTE=TERMOLE_COMMAND_BASE+38 };
typedef struct termole_shortcuts {
    uint16_t assigned[16][TERMOLE_SHORTCUT_COUNT];
    uint16_t replaced;
} termole_shortcuts;

static inline unsigned termole_shortcut(const termole_shortcuts *keys,unsigned key,unsigned mods)
{
    if (key>=TERMOLE_SHORTCUT_COUNT || mods>=16) return 0;
    unsigned action=keys->assigned[mods][key];
    if (!action && key>=TERMOLE_KEYPAD_BASE && key<TERMOLE_COMMAND_BASE) {
        key-=TERMOLE_KEYPAD_BASE;
        action=keys->assigned[mods][key];
    }
    if (!(keys->replaced & TERMOLE_SHORTCUT_COPY) &&
        ((key=='C' && mods==5) || (key==TERMOLE_COMMAND_COPY && !mods)))
        action|=TERMOLE_SHORTCUT_COPY;
    if (!(keys->replaced & TERMOLE_SHORTCUT_PASTE) &&
        ((key=='V' && mods==5) || (key==TERMOLE_COMMAND_PASTE && !mods)))
        action|=TERMOLE_SHORTCUT_PASTE;
    if (!(keys->replaced & ACTION_RELOAD) && key==116 && mods==5)
        action|=ACTION_RELOAD;
    if (!action && !(keys->replaced & TERMOLE_SHORTCUT_PRIMARY) && key==45 && mods==1)
        action=TERMOLE_SHORTCUT_PRIMARY;
    return action;
}
