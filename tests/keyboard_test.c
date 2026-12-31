#include "gui/keyboard.h"
#include "gui/wheel.h"
#include "core/unicode.h"
#include <stdio.h>
#include <string.h>

static int failures;

/* Check both the decoder and the in-place modified key encoder. */
static void modified_utf8_inputs(void)
{
    const struct { const char *input; const char *expected; } cases[] = {
        {"", NULL}, {"aa", NULL}, {"abcde", NULL}, {"\xff", NULL}, {"\xc3", NULL},
        {"\xed\xa0\x80", NULL}, {"\xf4\x90\x80\x80", NULL}, {"\xc0\xaf", NULL},
        {"a", "\033[27;5;97~"}, {"ö", "\033[27;5;246~"},
        {"\xef\xbf\xbd", "\033[27;5;65533~"}, {"🙂", "\033[27;5;128578~"}
    };
    for (size_t i=0;i<sizeof cases/sizeof *cases;i++) {
        termole_utf8_decoder decoder={0};
        uint32_t cp=0;
        const char *p=cases[i].input;
        size_t left=strlen(p);
        int single=termole_utf8_next(&decoder,&p,&left,&cp) && !decoder.malformed && !left;
        char commit[32]={0},original[32];
        size_t length=strlen(cases[i].input);
        memcpy(commit,cases[i].input,length);
        memcpy(original,commit,sizeof original);
        termole_modes modes={.modify_other_keys=2};
        size_t encoded=encode_modified_utf8(commit,length,KM_CTRL,modes,commit,sizeof commit);
        if (cases[i].expected) {
            if (encoded!=strlen(cases[i].expected) || memcmp(commit,cases[i].expected,encoded)) ++failures;
        } else if (encoded || memcmp(commit,original,sizeof original)) ++failures;
        if (encode_modified_utf8(original,length,KM_CTRL,modes,original,1) ||
            memcmp(original,cases[i].input,length)) ++failures;
        if (single!=(cases[i].expected!=NULL)) {
            fprintf(stderr,"modified UTF-8 input %zu: unexpected scalar count or validity\n",i);
            ++failures;
        } else if (single) {
            char out[32];
            size_t n=encode_modified_text(cp,KM_CTRL,(termole_modes){.modify_other_keys=2},out,sizeof out);
            if (n!=strlen(cases[i].expected) || memcmp(out,cases[i].expected,n)) ++failures;
        }
    }
}

static void check(int key, unsigned mods, int app, const char *expected)
{
    char out[16];
    size_t n = encode_special_key(key, mods, (termole_modes){.application_cursor = app}, 0, out, sizeof out);
    if (n != strlen(expected) || memcmp(out, expected, n)) {
        fprintf(stderr, "key=%d mods=%u app=%d failed (%zu bytes)\n", key, mods, app, n);
        ++failures;
    }
}

static void modified_keys(void)
{
    const uint16_t pair[]={0xd83d,0xde42,0,0};
    if (layout_scalar(pair,2)!=0x1f642 || layout_scalar((uint16_t[]){0x4e2d},1)!=0x4e2d ||
        layout_scalar(pair+1,1) || layout_scalar((uint16_t[]){0xd83d,'a'},2) ||
        layout_scalar((uint16_t[]){'a','b'},2)) ++failures;
    for (int count=-1;count<=5;++count)
        if (count!=2 && layout_scalar(pair,count)) ++failures;
    const struct { int key; unsigned mods; const char *sequence[2]; } cases[]={
        {SK_ENTER,KM_SUPER,{"\033[27;9;13~","\033[27;9;13~"}},
        {SK_ENTER,KM_ALT,{"\033\r","\033[27;3;13~"}},
        {SK_ESCAPE,KM_ALT,{"\033\033","\033\033"}},
        {SK_ESCAPE,KM_SHIFT|KM_SUPER,{"\033[27;10;27~","\033[27;10;27~"}},
        {SK_BACKSPACE,KM_CTRL,{"\b","\b"}},
        {SK_BACKSPACE,KM_SUPER,{"\177","\033[27;9;127~"}},
        {SK_BACKSPACE,KM_ALT|KM_CTRL,{"\033\b","\033[27;7;8~"}}
    };
    char out[64];
    for (size_t i=0;i<sizeof cases/sizeof *cases;++i) {
        for (int level=1;level<=2;++level) {
            const char *want=cases[i].sequence[level-1];
            termole_modes modes={.modify_other_keys=level};
            size_t n=encode_special_key(cases[i].key,cases[i].mods,modes,0,out,sizeof out);
            if (n!=strlen(want) || memcmp(out,want,n)) ++failures;
        }
        if (encode_kitty_key(cases[i].key,cases[i].mods,0,0,KEY_RELEASE,out,sizeof out)) ++failures;
    }
    size_t n=encode_kitty_key(SK_TAB,KM_SUPER,0,KITTY_DISAMBIGUATE,KEY_PRESS,out,sizeof out);
    if (n!=6 || memcmp(out,"\033[9;9u",6)) ++failures;
}

int keyboard_test(int argc,char **argv)
{
    modified_utf8_inputs();
    modified_keys();
    wheel_state wheel = {0};
    const struct { enum wheel_target target; unsigned mods; int delta; float scale; int expected; } cases[] = {
        {WHEEL_PRIMARY,0,39,3,0}, {WHEEL_PRIMARY,0,1,3,1},
        {WHEEL_PRIMARY,0,-95,3,-2}, {WHEEL_PRIMARY,0,15,3,0},
        {WHEEL_PRIMARY,0,120,1.5f,1}, {WHEEL_PRIMARY,0,120,1.5f,2},
        {WHEEL_ALTERNATE,0,39,3,0}, {WHEEL_TRACKING,0,119,1,0},
        {WHEEL_BINDING,KM_CTRL,119,1,0}, {WHEEL_BINDING,0,1,1,0},
        {WHEEL_PRIMARY,0,120,0,0}, {WHEEL_PRIMARY,0,-32768,1000,-273066}
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        if (wheel_accumulate(&wheel,cases[i].target,cases[i].mods,cases[i].delta,cases[i].scale)
            != cases[i].expected) {
            fprintf(stderr,"wheel step %zu failed\n",i);
            ++failures;
        }
    }
    const char *normal[] = {"OP","OQ","OR","OS","[15~","[17~","[18~","[19~","[20~","[21~","[23~","[24~"};
    const char *shift[] = {"[1;2P","[1;2Q","[1;2R","[1;2S","[15;2~","[17;2~",
                           "[18;2~","[19;2~","[20;2~","[21;2~","[23;2~","[24;2~"};
    const int keys[] = {SK_PAGE_UP,SK_PAGE_DOWN,SK_END,SK_HOME,SK_LEFT,SK_UP,SK_RIGHT,SK_DOWN,SK_INSERT,SK_DELETE};
    const char *super[] = {"5;9~","6;9~","1;9F","1;9H","1;9D","1;9A","1;9C","1;9B","2;9~","3;9~"};
    char expected[32];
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
    {
        const uint32_t invalid[] = {0, 31, 0xd800, 0xdfff, 0x110000, UINT32_MAX};
        for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i)
            if (encode_modified_text(invalid[i], KM_CTRL, modes, out, sizeof out)) ++failures;
        if (encode_modified_text('a', 0, modes, out, sizeof out)) ++failures;
        termole_modes both = modes;
        both.kitty_flags = KITTY_DISAMBIGUATE | KITTY_EVENTS;
        if (encode_modified_text('a', KM_CTRL, both, out, sizeof out)) ++failures;
        const char ctrl_a[] = "\033[97;5u";
        size_t n = encode_kitty_text('a', 'a', 'a', KM_CTRL, both.kitty_flags,
                                     KEY_PRESS, out, sizeof out);
        if (n != sizeof ctrl_a - 1 || memcmp(out, ctrl_a, n)) ++failures;
    }
    const struct { unsigned active, text, mods, flags; enum key_action action; const char *expected; } kitty[] = {
        {'a','a',4,31,KEY_PRESS,"\033[97;5u"}, {'a','A',5,31,KEY_REPEAT,"\033[97:65;6:2u"},
        {'a','A',1,31,KEY_PRESS,"\033[97:65;2;65u"}, {'a','A',1,31,KEY_RELEASE,"\033[97:65;2:3u"},
        {'a','a',0,31,KEY_PRESS,"\033[97;;97u"}, {1092,1092,0,31,KEY_PRESS,"\033[1092::97;;1092u"},
        {1092,1060,1,31,KEY_PRESS,"\033[1092:1060:97;2;1060u"},
        {128578,128578,0,31,KEY_PRESS,"\033[128578::97;;128578u"},
        {'a','a',4,3,KEY_PRESS,"\033[97;5u"}, {'a','a',4,3,KEY_REPEAT,"\033[97;5:2u"},
        {'a','a',4,3,KEY_RELEASE,"\033[97;5:3u"}, {'a','a',0,11,KEY_PRESS,"\033[97u"},
        {'a','A',192,11,KEY_PRESS,"\033[97;193u"},
        {'a','a',0,1,KEY_PRESS,""}, {'a','a',4,1,KEY_RELEASE,""}, {0xd800,'a',4,31,KEY_PRESS,""}
    };
    for (size_t i = 0; i < sizeof kitty/sizeof kitty[0]; ++i) {
        size_t n = encode_kitty_text(kitty[i].active, 'a', kitty[i].text, kitty[i].mods,
                                     kitty[i].flags, kitty[i].action, out, sizeof out);
        if (n != strlen(kitty[i].expected) || memcmp(out, kitty[i].expected, n)) ++failures;
    }
    const unsigned keypad[] = {57399,57400,57401,57402,57403,57404,57405,57406,57407,57408,
        57411,57413,57416,57412,57409,57410,57414,57415,57417,57418,57419,57420,57421,57422,
        57423,57424,57425,57426,57427};
    for (int k = SK_KP_0; k <= SK_KP_BEGIN; ++k) {
        if (k <= SK_KP_DIVIDE && encode_kitty_key(k,128,0,1,KEY_PRESS,out,sizeof out)) ++failures;
        for (int action = 1; action <= 3; ++action) {
            snprintf(expected, sizeof expected, "\033[%u;129%su", keypad[k-SK_KP_0],
                     action == 1 ? "" : action == 2 ? ":2" : ":3");
            size_t n = encode_kitty_key(k,128,0,11,action,out,sizeof out);
            if (n != strlen(expected) || memcmp(expected,out,n)) ++failures;
        }
    }
    for (int i = 0; i < 12; ++i) {
        snprintf(expected,sizeof expected,"\033[%du",57376+i);
        size_t n = encode_kitty_key(SK_F12+1+i,0,0,3,KEY_PRESS,out,sizeof out);
        if (n != strlen(expected) || memcmp(expected,out,n)) ++failures;
        snprintf(expected,sizeof expected,"\033[%d;5:3u",57376+i);
        n = encode_kitty_key(SK_F12+1+i,4,0,3,KEY_RELEASE,out,sizeof out);
        if (n != strlen(expected) || memcmp(expected,out,n)) ++failures;
    }
    const unsigned system_ids[] = {57361,57362,57363,57440,57438,57439,57435,57436,57432,57430};
    for (int k = SK_PRINT; k <= SK_PLAY_PAUSE; ++k) {
        for (int action = 1; action <= 3; ++action) {
            snprintf(expected, sizeof expected, "\033[%u;5%su", system_ids[k-SK_PRINT],
                     action == 1 ? "" : action == 2 ? ":2" : ":3");
            size_t n = encode_kitty_key(k,4,0,11,action,out,sizeof out);
            if (n != strlen(expected) || memcmp(expected,out,n)) ++failures;
            if (encode_kitty_key(k,4,0,0,action,out,sizeof out)) ++failures;
        }
    }
    const struct { int k, mods, text, flags, action; const char *seq; } special[] = {
        {SK_KP_DECIMAL,128,',',27,1,"\033[57409;129;44u"},
        {SK_KP_DECIMAL,128,'.',27,2,"\033[57409;129:2;46u"},
        {SK_KP_DECIMAL,128,'.',27,3,"\033[57409;129:3u"},
        {SK_LSHIFT,1,0,11,1,"\033[57441;2u"}, {SK_RSHIFT,0,0,11,3,"\033[57447;1:3u"},
        {SK_RCTRL,4,0,11,1,"\033[57448;5u"}, {SK_RSHIFT,0,0,3,3,""},
        {SK_SCROLL,0,0,1,1,"\033[57359u"}, {SK_NUM,0,0,1,1,""}, {SK_CAPS,0,0,1,1,""},
        {SK_MENU,0,0,1,2,"\033[57363u"}, {SK_MENU,0,0,1,3,""},
        {SK_PLAY_PAUSE,203,0,1,1,"\033[57430;204u"}, {SK_SCROLL,0,0,2,1,""},
        {SK_SCROLL,0,0,2,3,"\033[57359;1:3u"}, {SK_TAB,8,0,1,1,"\033[9;9u"}
    };
    for (size_t i = 0; i < sizeof special/sizeof special[0]; ++i) {
        size_t n = encode_kitty_key(special[i].k,special[i].mods,special[i].text,special[i].flags,
                                    special[i].action,out,sizeof out);
        if (n != strlen(special[i].seq) || memcmp(out,special[i].seq,n)) ++failures;
    }
    if (encode_kitty_key(SK_MENU,0,0,1,KEY_PRESS,out,2)) ++failures;
    return failures != 0;
}
