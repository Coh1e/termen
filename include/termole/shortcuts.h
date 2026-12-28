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
    ACTION_URL_LAUNCH=1u<<24, ACTION_URL_COPY=1u<<25, ACTION_URL_PERSISTENT=1u<<26,
    ACTION_SEARCH_START=1u<<27, ACTION_FULLSCREEN=1u<<28,
    ACTION_PIPE_VISIBLE=1u<<29, ACTION_PIPE_SCROLLBACK, ACTION_PIPE_SELECTED, ACTION_PIPE_OUTPUT,
    /* Ordinal IDs, outside pipe/regex ranges. No default chords. */
    ACTION_MAXIMIZE=0x30000000, ACTION_MINIMIZE
};
enum { TERMOLE_KEYPAD_BASE=256, TERMOLE_COMMAND_BASE=304, TERMOLE_SHORTCUT_COUNT=357,
       TERMOLE_COMMAND_COPY=TERMOLE_COMMAND_BASE+36, TERMOLE_COMMAND_PASTE=TERMOLE_COMMAND_BASE+38 };
enum { TERMOLE_TEXT_ACTION=0x40000000, TERMOLE_TEXT_CHORDS=256, TERMOLE_TEXT_BYTES=8192 };
typedef struct termole_text_binding {
    uint16_t key,mods,offset,length;
} termole_text_binding;

enum termole_mode_op {
    MODE_NONE,
    MODE_CANCEL,
    MODE_COMMIT,
    MODE_FIND_PREV,
    MODE_FIND_NEXT,
    MODE_CURSOR_LEFT,
    MODE_CURSOR_RIGHT,
    MODE_CURSOR_HOME,
    MODE_CURSOR_END,
    MODE_CURSOR_LEFT_WORD,
    MODE_CURSOR_RIGHT_WORD,
    MODE_DELETE_PREV,
    MODE_DELETE_NEXT,
    MODE_DELETE_PREV_WORD,
    MODE_DELETE_NEXT_WORD,
    MODE_DELETE_TO_START,
    MODE_DELETE_TO_END,
    MODE_EXTEND_CHAR,
    MODE_EXTEND_BACKWARD_CHAR,
    MODE_EXTEND_TO_WORD_BOUNDARY,
    MODE_EXTEND_BACKWARD_TO_WORD_BOUNDARY,
    MODE_EXTEND_TO_NEXT_WHITESPACE,
    MODE_EXTEND_BACKWARD_TO_NEXT_WHITESPACE,
    MODE_EXTEND_LINE_UP,
    MODE_EXTEND_LINE_DOWN,
    MODE_CLIPBOARD_PASTE,
    MODE_PRIMARY_PASTE,
    MODE_UNICODE_INPUT,
    MODE_SCROLLBACK_UP_PAGE,
    MODE_SCROLLBACK_DOWN_PAGE,
    MODE_SCROLLBACK_UP_HALF_PAGE,
    MODE_SCROLLBACK_DOWN_HALF_PAGE,
    MODE_SCROLLBACK_UP_LINE,
    MODE_SCROLLBACK_DOWN_LINE,
    MODE_SCROLLBACK_HOME,
    MODE_SCROLLBACK_END,
    MODE_URL_CANCEL,
    MODE_URL_TOGGLE_URL_VISIBLE,
};
typedef struct termole_mode_binding {
    uint16_t key;
    uint8_t mods,op;
} termole_mode_binding;
typedef struct termole_mode_keys {
    uint64_t replaced;
    uint16_t count;
    termole_mode_binding bindings[256];
} termole_mode_keys;

typedef struct termole_shortcuts {
    termole_mode_keys modes;
    char bytes[TERMOLE_TEXT_BYTES];
    termole_text_binding text[TERMOLE_TEXT_CHORDS];
    uint16_t used,count;
    uint32_t assigned[16][TERMOLE_SHORTCUT_COUNT];
    uint32_t replaced;
} termole_shortcuts;

/* A negative result denotes a conflict until all overrides are applied. */
static inline int termole_mode_lookup(const termole_shortcuts *keys,int url,unsigned key,unsigned mods)
{
    static const termole_mode_binding defaults[]={
        {'G',4,MODE_CANCEL},{'C',4,MODE_CANCEL},{27,0,MODE_CANCEL},
        {13,0,MODE_COMMIT},
        {'R',4,MODE_FIND_PREV},
        {'S',4,MODE_FIND_NEXT},
        {37,0,MODE_CURSOR_LEFT},{'B',4,MODE_CURSOR_LEFT},
        {39,0,MODE_CURSOR_RIGHT},{'F',4,MODE_CURSOR_RIGHT},
        {36,0,MODE_CURSOR_HOME},{'A',4,MODE_CURSOR_HOME},
        {35,0,MODE_CURSOR_END},{'E',4,MODE_CURSOR_END},
        {37,4,MODE_CURSOR_LEFT_WORD},{'B',2,MODE_CURSOR_LEFT_WORD},
        {39,4,MODE_CURSOR_RIGHT_WORD},{'F',2,MODE_CURSOR_RIGHT_WORD},
        {8,0,MODE_DELETE_PREV},
        {46,0,MODE_DELETE_NEXT},
        {8,2,MODE_DELETE_PREV_WORD},{8,4,MODE_DELETE_PREV_WORD},
        {'D',2,MODE_DELETE_NEXT_WORD},{46,4,MODE_DELETE_NEXT_WORD},
        {'U',4,MODE_DELETE_TO_START},
        {'K',4,MODE_DELETE_TO_END},
        {39,1,MODE_EXTEND_CHAR},
        {37,1,MODE_EXTEND_BACKWARD_CHAR},
        {39,5,MODE_EXTEND_TO_WORD_BOUNDARY},{'W',4,MODE_EXTEND_TO_WORD_BOUNDARY},
        {37,5,MODE_EXTEND_BACKWARD_TO_WORD_BOUNDARY},
        {'W',5,MODE_EXTEND_TO_NEXT_WHITESPACE},
        {38,1,MODE_EXTEND_LINE_UP},
        {40,1,MODE_EXTEND_LINE_DOWN},
        {'V',4,MODE_CLIPBOARD_PASTE},{'Y',4,MODE_CLIPBOARD_PASTE},{'V',5,MODE_CLIPBOARD_PASTE},{TERMOLE_COMMAND_PASTE,0,MODE_CLIPBOARD_PASTE},
        {45,1,MODE_PRIMARY_PASTE},
        {33,1,MODE_SCROLLBACK_UP_PAGE},
        {34,1,MODE_SCROLLBACK_DOWN_PAGE},
        {27,0,MODE_URL_CANCEL},{'C',4,MODE_URL_CANCEL},{'G',4,MODE_URL_CANCEL},{'D',4,MODE_URL_CANCEL},
        {'T',0,MODE_URL_TOGGLE_URL_VISIBLE},
    };
    const termole_mode_keys *map=keys ? &keys->modes : 0;
    int found=0;
    for (int pass=0;pass<2;++pass) {
        const termole_mode_binding *list=pass && map ? map->bindings : defaults;
        unsigned count=pass ? (map ? map->count : 0) : sizeof defaults/sizeof *defaults;
        for (unsigned i=0;i<count;++i) {
            const termole_mode_binding *b=&list[i];
            if (b->key!=key || b->mods!=mods || (b->op>=MODE_URL_CANCEL)!=url) continue;
            if (!pass && map && (map->replaced & (UINT64_C(1)<<b->op))) continue;
            if (found) return -1;
            found=b->op;
        }
    }
    return found;
}

/* Low two bits select the text source. Higher bits select the command
   offset in that source's NUL-separated string buffer. Offset zero keeps
   the original single-command action IDs. */
enum { TERMOLE_PIPE_BYTES=16384, TERMOLE_PIPE_TARGETS=1024,
       TERMOLE_MOUSE_PIPE=ACTION_PIPE_VISIBLE+4*TERMOLE_PIPE_BYTES };
static inline int termole_pipe_action(unsigned action)
{
    return action>=ACTION_PIPE_VISIBLE && action<TERMOLE_MOUSE_PIPE+4*TERMOLE_PIPE_BYTES;
}

enum { TERMOLE_REGEX_BASE=TERMOLE_MOUSE_PIPE+4*TERMOLE_PIPE_BYTES };
static inline int termole_regex_action(unsigned action)
{
    return action>=TERMOLE_REGEX_BASE && action<TERMOLE_REGEX_BASE+2*TERMOLE_PIPE_TARGETS;
}
static inline unsigned termole_regex_index(unsigned action) { return (action-TERMOLE_REGEX_BASE)/2; }
static inline int termole_regex_launch(unsigned action) { return action&1u; }
static inline int termole_target_action(unsigned action)
{
    return termole_pipe_action(action) || termole_regex_action(action) ||
           action==ACTION_MAXIMIZE || action==ACTION_MINIMIZE;
}

static inline unsigned termole_pipe_source(unsigned action) { return action&3u; }
static inline unsigned termole_pipe_offset(unsigned action) { return ((action-ACTION_PIPE_VISIBLE)/4)%TERMOLE_PIPE_BYTES; }

static inline int termole_history_action(unsigned action)
{
    return (termole_pipe_action(action) && termole_pipe_source(action)==1) || (action>=ACTION_SCROLL_UP_PAGE && action<=ACTION_PROMPT_NEXT);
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
    unsigned assigned=keys->assigned[mods][key],action=0;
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
    if (mods==5 && key==122 && !(keys->replaced & ACTION_FULLSCREEN)) action|=ACTION_FULLSCREEN;
    if (mods==5 && key=='R' && !(keys->replaced & ACTION_SEARCH_START)) action|=ACTION_SEARCH_START;
    if (mods==5 && key=='O' && !(keys->replaced & ACTION_URL_LAUNCH)) action|=ACTION_URL_LAUNCH;
    if (mods==5 && key=='U' && !(keys->replaced & ACTION_UNICODE_INPUT)) action|=ACTION_UNICODE_INPUT;
    if (mods==5 && key=='N' && !(keys->replaced & ACTION_SPAWN_TERMINAL)) action|=ACTION_SPAWN_TERMINAL;
    if (mods==5 && key=='X' && !(keys->replaced & ACTION_PROMPT_NEXT)) action|=ACTION_PROMPT_NEXT;
    if (((key==187 && (mods==4 || mods==5)) || (key==107 && mods==4)) &&
        !(keys->replaced & ACTION_FONT_INCREASE)) action|=ACTION_FONT_INCREASE;
    if ((key==189 || key==109) && mods==4 && !(keys->replaced & ACTION_FONT_DECREASE)) action|=ACTION_FONT_DECREASE;
    if ((key=='0' || key==96) && mods==4 && !(keys->replaced & ACTION_FONT_RESET)) action|=ACTION_FONT_RESET;
    /* Target actions are ordinal IDs. Never merge an index with flags. */
    if (termole_target_action(assigned)) return action ? UINT32_MAX : assigned;
    return action|assigned;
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
