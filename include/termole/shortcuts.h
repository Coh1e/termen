#pragma once
#include <stdint.h>

/* Modifier bits match the keyboard encoder. Ordinary keys use virtual key
   codes, keypad navigation and application commands occupy separate ranges. */
enum { TERMOLE_SHORTCUT_COPY=1, TERMOLE_SHORTCUT_PASTE=2, TERMOLE_SHORTCUT_PRIMARY=4 };
enum config_action {
    ACTION_NONE=0, ACTION_THEME_TOGGLE=8, ACTION_THEME_DARK=16, ACTION_THEME_LIGHT=32,
    ACTION_NOOP=64, ACTION_QUIT=128, ACTION_RELOAD=256,
    ACTION_SCROLL_UP_PAGE=512,
    ACTION_SCROLL_DOWN_PAGE=1024,
    ACTION_SCROLL_UP_HALF_PAGE=2048,
    ACTION_SCROLL_DOWN_HALF_PAGE=4096,
    ACTION_SCROLL_UP_LINE=8192,
    ACTION_SCROLL_DOWN_LINE=16384,
    ACTION_SCROLL_HOME=32768,
    ACTION_SCROLL_END=65536,
    ACTION_PROMPT_PREV=131072, ACTION_PROMPT_NEXT=262144,
    ACTION_FONT_INCREASE=524288, ACTION_FONT_DECREASE=1048576, ACTION_FONT_RESET=2097152,
    ACTION_SPAWN_TERMINAL=4194304, ACTION_UNICODE_INPUT=8388608,
    ACTION_URL_LAUNCH=1u<<24, ACTION_URL_COPY=1u<<25, ACTION_URL_PERSISTENT=1u<<26
};
enum { TERMOLE_KEYPAD_BASE=256, TERMOLE_COMMAND_BASE=304, TERMOLE_SHORTCUT_COUNT=357,
       TERMOLE_COMMAND_COPY=TERMOLE_COMMAND_BASE+36, TERMOLE_COMMAND_PASTE=TERMOLE_COMMAND_BASE+38 };
enum { TERMOLE_TEXT_ACTION=0x40000000, TERMOLE_TEXT_CHORDS=256, TERMOLE_TEXT_BYTES=8192 };
typedef struct termole_text_binding {
    uint16_t key,mods,offset,length;
} termole_text_binding;

typedef struct termole_shortcuts {
    char bytes[TERMOLE_TEXT_BYTES];
    termole_text_binding text[TERMOLE_TEXT_CHORDS];
    uint16_t used,count;
    uint32_t assigned[16][TERMOLE_SHORTCUT_COUNT];
    uint32_t replaced;
} termole_shortcuts;

static inline int termole_history_action(unsigned action)
{
    return action>=ACTION_SCROLL_UP_PAGE && action<=ACTION_PROMPT_NEXT;
}

/* Positive deltas move toward the live prompt. */
static inline int termole_scroll_delta(unsigned action,int rows)
{
    int half=rows>1 ? rows/2 : 1;
    switch (action) {
    case ACTION_SCROLL_UP_PAGE: return -rows;
    case ACTION_SCROLL_DOWN_PAGE: return rows;
    case ACTION_SCROLL_UP_HALF_PAGE: return -half;
    case ACTION_SCROLL_DOWN_HALF_PAGE: return half;
    case ACTION_SCROLL_UP_LINE: return -1;
    case ACTION_SCROLL_DOWN_LINE: return 1;
    case ACTION_SCROLL_HOME: return -INT32_MAX;
    case ACTION_SCROLL_END: return INT32_MAX;
    default: return 0;
    }
}

static inline unsigned termole_bound_action(const termole_shortcuts *keys,unsigned key,unsigned mods)
{
    if (key>=TERMOLE_SHORTCUT_COUNT || mods>=16) return 0;
    unsigned action=keys->assigned[mods][key];
    if (!(keys->replaced & TERMOLE_SHORTCUT_COPY) &&
        ((key=='C' && mods==5) || (key==TERMOLE_COMMAND_COPY && !mods)))
        action|=TERMOLE_SHORTCUT_COPY;
    if (!(keys->replaced & TERMOLE_SHORTCUT_PASTE) &&
        ((key=='V' && mods==5) || (key==TERMOLE_COMMAND_PASTE && !mods)))
        action|=TERMOLE_SHORTCUT_PASTE;
    if (!(keys->replaced & ACTION_RELOAD) && key==116 && mods==5)
        action|=ACTION_RELOAD;
    if (mods==1 && key==33 && !(keys->replaced & ACTION_SCROLL_UP_PAGE)) action|=ACTION_SCROLL_UP_PAGE;
    if (mods==1 && key==34 && !(keys->replaced & ACTION_SCROLL_DOWN_PAGE)) action|=ACTION_SCROLL_DOWN_PAGE;
    if (mods==5 && key=='Z' && !(keys->replaced & ACTION_PROMPT_PREV)) action|=ACTION_PROMPT_PREV;
    if (mods==5 && key=='O' && !(keys->replaced & ACTION_URL_LAUNCH)) action|=ACTION_URL_LAUNCH;
    if (mods==5 && key=='U' && !(keys->replaced & ACTION_UNICODE_INPUT)) action|=ACTION_UNICODE_INPUT;
    if (mods==5 && key=='N' && !(keys->replaced & ACTION_SPAWN_TERMINAL)) action|=ACTION_SPAWN_TERMINAL;
    if (mods==5 && key=='X' && !(keys->replaced & ACTION_PROMPT_NEXT)) action|=ACTION_PROMPT_NEXT;
    if (((key==187 && (mods==4 || mods==5)) || (key==107 && mods==4)) &&
        !(keys->replaced & ACTION_FONT_INCREASE)) action|=ACTION_FONT_INCREASE;
    if ((key==189 || key==109) && mods==4 && !(keys->replaced & ACTION_FONT_DECREASE)) action|=ACTION_FONT_DECREASE;
    if ((key=='0' || key==96) && mods==4 && !(keys->replaced & ACTION_FONT_RESET)) action|=ACTION_FONT_RESET;
    return action;
}

static inline unsigned termole_shortcut(const termole_shortcuts *keys,unsigned key,unsigned mods)
{
    if (key>=TERMOLE_SHORTCUT_COUNT || mods>=16) return 0;
    for (;;) {
        for (unsigned i=0;i<keys->count && i<TERMOLE_TEXT_CHORDS;++i)
            if (keys->text[i].key==key && keys->text[i].mods==mods) return TERMOLE_TEXT_ACTION+i;
        unsigned action=termole_bound_action(keys,key,mods);
        if (action) return action;
        if (key<TERMOLE_KEYPAD_BASE || key>=TERMOLE_COMMAND_BASE) break;
        key-=TERMOLE_KEYPAD_BASE;
    }
    return !(keys->replaced & TERMOLE_SHORTCUT_PRIMARY) && key==45 && mods==1 ?
        TERMOLE_SHORTCUT_PRIMARY : 0;
}

static inline const char *termole_shortcut_bytes(const termole_shortcuts *keys,unsigned action,unsigned *size)
{
    unsigned i=action-TERMOLE_TEXT_ACTION;
    if (i>=keys->count || i>=TERMOLE_TEXT_CHORDS) return 0;
    const termole_text_binding *b=&keys->text[i];
    if (b->offset+b->length>TERMOLE_TEXT_BYTES) return 0;
    *size=b->length;
    return keys->bytes+b->offset;
}
