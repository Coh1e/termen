#if !defined(_WIN32) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700
#endif
#include "common/diagnostic.h"
#include "gui/bitmap.h"
#include <limits.h>
#include <float.h>
#include <math.h>
#include "config.h"
#include "launch.h"
#include "notice_command.h"
#include "core/links.h"
#include "core/app_id.h"
#include "script_files.h"
#include "lua_modules.h"
#include "module_url.h"
#include "host.h"
#include <lauxlib.h>
#ifdef _WIN32
#include <windows.h>
#include "plugins.h"
#include "cli/parser.h"
#else
#include <sys/stat.h>
#include <unistd.h>
#endif
#include <errno.h>
#include <stdlib.h>
#include <string.h>

/* Standalone themes start from the same ANSI colors. The C embedding API
   retains its own defaults when the caller supplies no palette. */
#define APP_ANSI_COLORS \
    .palette_mask = {0xffffu}, .palette = { \
        0x1d1f21, 0xcc6666, 0xb5bd68, 0xf0c674, 0x81a2be, 0xb294bb, 0x8abeb7, 0xc5c8c6, \
        0x666666, 0xd54e53, 0xb9ca4a, 0xe7c547, 0x7aa6da, 0xc397d8, 0x70c0b1, 0xeaeaea }

static const startup_config defaults = {
    .button_colors={UINT32_MAX,UINT32_MAX,UINT32_MAX},
    .double_click_maximize=true, .frame_colors={UINT32_MAX,UINT32_MAX,UINT32_MAX},
    .render_lower_ns=500000, .render_upper_ns=8333333,
    .mouse=MOUSE_DEFAULTS,
    .inactive = {.style = {APP_ANSI_COLORS, .dim_white = 1}, .foreground = 0, .background = 0xffffff, .has_foreground = true, .has_background = true},
    .style = {APP_ANSI_COLORS, .insert_uppercase = 1, .url_style = 4, .url_letters = {{'S','A','D','F','J','K','L','E','W','C','M','P','G','H'},14},
              .dim_amount = 1.5f, .bold_amount = 1.3f, .beam = 1.5f, .beam_points = 1, .cursor_shape = 3, .unfocused_cursor = 1, .blink_ms = 500},
    .font_step = 0.5, .resize_keep_grid = true, .layout = {.left=8, .right=8, .top=6, .bottom=6, .snap = true, .delay_ms = 100, .caption=26, .button=26},
    .scrollback_lines = 1000,
    .long_press_delay = 400,
    .scroll_multiplier = 3,
    .selection_target = TERMOLE_SELECTION_PRIMARY,
    .title = "Termen", .columns = 80, .rows = 24,
    .foreground = 0xcccccc, .background = 0x0c0c0c
};

#undef APP_ANSI_COLORS

static bool positive_number(const char **text, unsigned *out, unsigned limit)
{
    const char *p = *text;
    unsigned n = 0;
    while (*p >= '0' && *p <= '9') {
        n = n * 10 + (unsigned)(*p++ - '0');
        if (n > limit) return false;
    }
    if (!n) return false;
    *text = p;
    *out = n;
    return true;
}

static bool number(const char **text, unsigned *out)
{
    return positive_number(text,out,1000);
}

static bool add_feature(termole_face *face,const char *s)
{
    unsigned tag=0,value=1;
    for (unsigned i=0;i<4;++i) {
        unsigned c=(unsigned char)*s++;
        if (!(c>='a' && c<='z') && !(c>='A' && c<='Z') && !(c>='0' && c<='9')) return false;
        tag|=c<<(8*i);
    }
    if (*s) {
        if (*s++!='=' || !*s) return false;
        value=0;
        while (*s) {
            unsigned digit=(unsigned)(*s++-'0');
            if (digit>9 || value>(UINT32_MAX-digit)/10) return false;
            value=value*10+digit;
        }
    }
    unsigned i=0;
    while (i<face->feature_count && face->features[i].tag!=tag) ++i;
    if (i>=sizeof face->features/sizeof *face->features) return false;
    if (i==face->feature_count) ++face->feature_count;
    face->features[i].tag=tag;
    face->features[i].value=value;
    return true;
}

static bool parse_face(termole_face *face,const char *suffix,const char *end)
{
    static const struct { const char *name; unsigned value; } weights[]={
        {"thin",100},{"extralight",200},{"light",300},{"semilight",350},{"regular",400},
        {"normal",400},{"medium",500},{"semibold",600},{"demibold",600},{"bold",700},
        {"extrabold",800},{"black",900},{"heavy",900},{"extrablack",950}
    };
    bool slant=false, antialias=false;
    while (suffix && suffix<end) {
        const char *start=suffix+1;
        suffix=memchr(start,':',(size_t)(end-start));
        size_t n=(size_t)((suffix ? suffix : end)-start);
        char part[64];
        if (!n || n>=sizeof part) return false;
        memcpy(part,start,n);
        part[n]=0;
        if (!strncmp(part,"weight=",7) && !face->weight) {
            for (size_t i=0;i<sizeof weights/sizeof *weights;++i)
                if (!strcmp(part+7,weights[i].name)) face->weight=weights[i].value;
            if (!face->weight) return false;
        } else if (!strncmp(part,"slant=",6) && !slant) {
            slant=true;
            if (!strcmp(part+6,"italic")) face->slant=2;
            else if (!strcmp(part+6,"oblique")) face->slant=1;
            else if (strcmp(part+6,"roman") && strcmp(part+6,"normal")) return false;
        } else if (!strncmp(part,"fontfeatures=",13)) {
            if (!add_feature(face,part+13)) return false;
        } else if (!strncmp(part,"antialias=",10) && !antialias) {
            antialias=true;
            if (!strcmp(part+10,"false")) face->no_antialias=1;
            else if (strcmp(part+10,"true")) return false;
        } else {
            if (face->points || face->pixels) return false;
            bool points=!strncmp(part,"size=",5);
            if (!points && strncmp(part,"pixelsize=",10)) return false;
            const char *p=part+(points ? 5 : 10);
            if (*p<'0' || *p>'9') return false;
            double value=0;
            while (*p>='0' && *p<='9') value=value*10+(*p++-'0');
            if (*p=='.') {
                ++p;
                if (*p<'0' || *p>'9') return false;
                double place=0.1;
                while (*p>='0' && *p<='9') { value+=(*p++-'0')*place; place*=0.1; }
            }
            double px=points ? value*4/3 : value;
            if (*p || px<6 || px>96) return false;
            if (points) face->points=value;
            else face->pixels=value;
        }
    }
    return true;
}

static bool parse_families(termole_face_list *out,const char *text)
{
    termole_face_list list={0};
    size_t used=0;
    unsigned count=0;
    const char *last_comma=strrchr(text,',');
    const char *first_colon=strchr(text,':');
    list.individual=last_comma && first_colon && first_colon<last_comma;
    for (;;) {
        const char *comma=strchr(text,',');
        const char *end=comma ? comma : text+strlen(text);
        while (end>text && (end[-1]==' ' || end[-1]=='\t')) --end;
        while (text<end && (*text==' ' || *text=='\t')) ++text;
        const char *suffix=memchr(text,':',(size_t)(end-text));
        const char *last=suffix ? suffix : end;
        while (last>text && (last[-1]==' ' || last[-1]=='\t')) --last;
        size_t len=(size_t)(last-text);
        if (!len || count>=8 || used+len+(count!=0)>=sizeof list.names) return false;
        if (count) list.names[used++]=',';
        memcpy(list.names+used,text,len);
        used+=len;
        if (!parse_face(&list.faces[list.individual ? count : 0],suffix,end)) return false;
        ++count;
        if (!comma) break;
        text=comma+1;
    }
    *out=list;
    return true;
}

static bool parse_font(startup_config *c,const char *text,unsigned style)
{
    termole_face_list list;
    if (!parse_families(&list,text)) return false;
    if (!style) {
        strcpy(c->families,list.names);
        size_t first=strcspn(list.names,",");
        memcpy(c->family,list.names,first);
        c->family[first]=0;
        termole_face *base=&list.faces[0];
        if (base->points || base->pixels) {
            c->points=(unsigned)(base->points+0.5);
            c->pixels=(unsigned)((base->points ? base->points*4/3 : base->pixels)+0.5);
        } else {
            base->points=c->face_sizes.lists[0].faces[0].points;
            base->pixels=c->face_sizes.lists[0].faces[0].pixels;
        }
    }
    c->face_sizes.lists[style]=list;
    return true;
}

static bool rgb_value(const char *s, uint32_t *value)
{
    if (*s == '#') ++s;
    if (strlen(s) != 6 || strspn(s, "0123456789abcdefABCDEF") != 6) return false;
    *value = (uint32_t)strtoul(s, NULL, 16);
    return true;
}

static bool dimension(const char **text, uint16_t *out)
{
    if (**text < '0' || **text > '9') return false;
    unsigned n = 0;
    do {
        n = n * 10 + (unsigned)(*(*text)++ - '0');
        if (n > 1000) return false;
    } while (**text >= '0' && **text <= '9');
    *out = (uint16_t)n;
    return true;
}

void config_set_theme(startup_config *c, bool light)
{
    if (c->light == light) return;
    theme_colors previous = {c->foreground, c->background, c->has_foreground, c->has_background, c->style, c->flash, c->sixel, c->effect};
    c->effect=c->inactive.effect;
    c->sixel=c->inactive.sixel;
    c->flash = c->inactive.flash;
    c->foreground = c->inactive.foreground;
    c->background = c->inactive.background;
    c->has_foreground = c->inactive.has_foreground;
    c->has_background = c->inactive.has_background;
    c->style = c->inactive.style;
    c->style.bold_bright = previous.style.bold_bright;
    c->style.bold_amount = previous.style.bold_amount;
    c->style.dim_amount = previous.style.dim_amount;
    /* Padding and cursor geometry are shared by both palettes. */
    c->style.indicator_position = previous.style.indicator_position;
    c->style.url_letters = previous.style.url_letters;
    c->style.url_style = previous.style.url_style;
    c->style.insert_uppercase = previous.style.insert_uppercase;
    c->style.osc8_always = previous.style.osc8_always;
    memcpy(c->style.indicator_format, previous.style.indicator_format, sizeof c->style.indicator_format);
    c->style.pad_x = previous.style.pad_x;
    c->style.pad_y = previous.style.pad_y;
    c->style.cursor_shape = previous.style.cursor_shape;
    c->style.unfocused_cursor = previous.style.unfocused_cursor;
    c->style.underline_thickness = previous.style.underline_thickness;
    c->style.beam = previous.style.beam;
    c->style.beam_points = previous.style.beam_points;
    c->style.underline_points = previous.style.underline_points;
    c->style.blink = previous.style.blink;
    c->style.blink_ms = previous.style.blink_ms;
    c->inactive = previous;
    c->light = light;
}

bool config_font_step(startup_config *cfg,double value,const char *unit)
{
    if (!(value>0 && value<=32767)) return false;
    if (!unit) cfg->step_unit=STEP_POINTS;
    else if (!strcmp(unit,"px")) cfg->step_unit=STEP_PIXELS;
    else if (!strcmp(unit,"%") && 1+value/100>1) cfg->step_unit=STEP_PERCENT;
    else return false;
    cfg->font_step=value;
    return true;
}

bool config_zoom_action(startup_config *cfg,unsigned action,unsigned dpi,unsigned fallback)
{
    if (action==ACTION_FONT_RESET) { cfg->zoom=(termole_zoom){0}; return true; }
    if (action!=ACTION_FONT_INCREASE && action!=ACTION_FONT_DECREASE) return false;
    double step=cfg->font_step;
    int sign=action==ACTION_FONT_INCREASE ? 1 : -1;
    termole_zoom z=cfg->zoom;
    if (cfg->step_unit==STEP_PERCENT) {
        double scale=1+step/100;
        if (sign<0) scale=1/scale;
        z.factor=(z.factor ? z.factor : 1)*scale;
        z.points*=scale;
        z.pixels*=scale;
    } else if (cfg->step_unit==STEP_PIXELS) z.pixels+=sign*step;
    else z.points+=sign*step;
    double base=cfg->points ? cfg->points*96.0/72 : cfg->pixels ? cfg->pixels : fallback;
    double before=termole_font_pixels(cfg->zoom,base,dpi), after=termole_font_pixels(z,base,dpi);
    before=termole_face_em(&cfg->face_sizes,0,cfg->zoom,dpi,before);
    after=termole_face_em(&cfg->face_sizes,0,z,dpi,after);
    unsigned i=0;
    /* The first installed family can be a later entry with a different size. */
    while (i<8 && termole_face_em(&cfg->face_sizes,i,z,dpi,after)==
                  termole_face_em(&cfg->face_sizes,i,cfg->zoom,dpi,before)) ++i;
    if (i==8) return false;
    cfg->zoom=z;
    return true;
}

bool config_theme_action(startup_config *cfg, enum config_action action)
{
    if (action == ACTION_THEME_TOGGLE) config_set_theme(cfg, !cfg->light);
    else if (action == ACTION_THEME_LIGHT || action == ACTION_THEME_DARK)
        config_set_theme(cfg, action == ACTION_THEME_LIGHT);
    else return false;
    return true;
}

unsigned config_key(const char *name,unsigned *mods)
{
    static const struct { const char *name; unsigned key; } names[]={
        {"BACKSPACE",8},{"TAB",9},{"RETURN",13},{"ESCAPE",27},{"SPACE",32},
        {"PAUSE",19},{"CAPS_LOCK",20},{"PRINT",44},{"MENU",93},{"NUM_LOCK",144},{"SCROLL_LOCK",145},
        {"QUOTELEFT",192},{"QUOTERIGHT",222},{"SEMICOLON",186},{"EQUAL",187},{"COMMA",188},
        {"MINUS",189},{"PERIOD",190},{"SLASH",191},{"GRAVE",192},{"BRACKETLEFT",219},
        {"BACKSLASH",220},{"BRACKETRIGHT",221},{"APOSTROPHE",222},
        {"XF86BACK",166},{"XF86FORWARD",167},{"XF86REFRESH",168},{"XF86STOP",169},
        {"XF86SEARCH",170},{"XF86FAVORITES",171},{"XF86HOMEPAGE",172},{"XF86AUDIOMUTE",173},
        {"XF86AUDIOLOWERVOLUME",174},{"XF86AUDIORAISEVOLUME",175},{"XF86AUDIONEXT",176},
        {"XF86AUDIOPREV",177},{"XF86AUDIOSTOP",178},{"XF86AUDIOPLAY",179},{"XF86AUDIOPLAYPAUSE",179},
        {"XF86MAIL",180},{"XF86AUDIOMEDIA",181},{"XF86LAUNCH1",182},{"XF86LAUNCH2",183}
    };
    static const struct { const char *name; unsigned id; } commands[]={
        {"XF86AUDIOMICMUTE",24},{"HELP",27},{"FIND",28},{"XF86NEW",29},{"XF86OPEN",30},
        {"XF86CLOSE",31},{"XF86SAVE",32},{"XF86PRINT",33},{"UNDO",34},{"REDO",35},
        {"XF86COPY",36},{"XF86CUT",37},{"XF86PASTE",38},{"XF86REPLY",39},{"XF86MAILFORWARD",40},
        {"XF86SEND",41},{"XF86AUDIOPAUSE",47},{"XF86AUDIORECORD",48},{"XF86AUDIOFORWARD",49},
        {"XF86AUDIOREWIND",50},{"XF86CHANNELUP",51},{"XF86CHANNELDOWN",52}
    };
    static const struct { const char *name; unsigned key; } shifted[]={
        {"ISO_LEFT_TAB",9},{"COLON",186},{"PLUS",187},{"LESS",188},{"UNDERSCORE",189},
        {"GREATER",190},{"QUESTION",191},{"ASCIITILDE",192},{"BRACELEFT",219},{"BAR",220},
        {"BRACERIGHT",221},{"QUOTEDBL",222},{"EXCLAM",'1'},{"AT",'2'},{"NUMBERSIGN",'3'},
        {"DOLLAR",'4'},{"PERCENT",'5'},{"ASCIICIRCUM",'6'},{"AMPERSAND",'7'},{"ASTERISK",'8'},
        {"PARENLEFT",'9'},{"PARENRIGHT",'0'}
    };
    static const struct { const char *name; unsigned key; } navigation[]={
        {"PRIOR",33},{"PAGE_UP",33},{"NEXT",34},{"PAGE_DOWN",34},{"END",35},{"HOME",36},
        {"LEFT",37},{"UP",38},{"RIGHT",39},{"DOWN",40},{"INSERT",45},{"DELETE",46}
    };
    char upper[40];
    if (!name || !*name || strlen(name)>=sizeof upper) return 0;
    for (size_t i=0;;++i) {
        upper[i]=name[i]>='a' && name[i]<='z' ? name[i]-32 : name[i];
        if (!name[i]) break;
    }
    bool keypad=!strncmp(upper,"KP_",3);
    const char *s=upper+(keypad ? 3 : 0);
    for (size_t i=0;i<sizeof navigation/sizeof *navigation;++i)
        if (!strcmp(s,navigation[i].name)) return navigation[i].key+(keypad ? TERMOLE_KEYPAD_BASE : 0);
    if (keypad) {
        static const char *ops[]={"MULTIPLY","ADD","SEPARATOR","SUBTRACT","DECIMAL","DIVIDE"};
        if (*s>='0' && *s<='9' && !s[1]) return 96+*s-'0';
        if (!strcmp(s,"ENTER")) return TERMOLE_KEYPAD_BASE+13;
        if (!strcmp(s,"BEGIN")) return TERMOLE_KEYPAD_BASE+12;
        for (unsigned i=0;i<6;++i) if (!strcmp(s,ops[i])) return 106+i;
        return 0;
    }
    if (!s[1] && ((*s>='A' && *s<='Z') || (*s>='0' && *s<='9'))) return (unsigned)*s;
    if ((*s=='F' || *s=='L' || *s=='R') && s[1]>='0' && s[1]<='9') {
        const char *p=s+1;
        unsigned n;
        if (strlen(s)>3 || (*s!='F' && *p=='0') || !number(&p,&n) || *p) return 0;
        if (*s=='F' && n<=24) return 111+n;
        if (*s=='L' && n<=10) return 121+n;
        if (*s=='R' && n<=4) return 131+n;
        return 0;
    }
    for (size_t i=0;i<sizeof names/sizeof *names;++i)
        if (!strcmp(s,names[i].name)) return names[i].key;
    for (size_t i=0;i<sizeof shifted/sizeof *shifted;++i)
        if (!strcmp(s,shifted[i].name)) { *mods|=1; return shifted[i].key; }
    for (size_t i=0;i<sizeof commands/sizeof *commands;++i)
        if (!strcmp(s,commands[i].name)) return TERMOLE_COMMAND_BASE+commands[i].id;
    return 0;
}

static int hex_value(unsigned char c)
{
    if (c>='0' && c<='9') return c-'0';
    if (c>='a' && c<='f') return c-'a'+10;
    if (c>='A' && c<='F') return c-'A'+10;
    return -1;
}

static bool decode_binding(const char *encoded,char *bytes,unsigned *length)
{
    unsigned n=0;
    while (*encoded) {
        if (n>=TERMOLE_TEXT_BYTES) return false;
        if (encoded[0]=='\\' && encoded[1]=='x') {
            int a=hex_value(encoded[2]);
            if (a<0) return false;
            int b=hex_value(encoded[3]);
            if (b<0) return false;
            bytes[n++]=(char)(a*16+b);
            encoded+=4;
        } else bytes[n++]=*encoded++;
    }
    *length=n;
    return n!=0;
}

/* All aliases of a byte sequence share one contiguous payload. Replace by
   decoded value so a script can remove a binding using another spelling. */
static void remove_text(termole_shortcuts *keys,const char *bytes,unsigned length)
{
    unsigned keep=0,offset=keys->used;
    for (unsigned i=0;i<keys->count;++i) {
        termole_text_binding b=keys->text[i];
        if (b.length==length && !memcmp(keys->bytes+b.offset,bytes,length)) {
            offset=b.offset;
            continue;
        }
        if (b.offset>offset) b.offset-=length;
        keys->text[keep++]=b;
    }
    if (offset<keys->used) {
        memmove(keys->bytes+offset,keys->bytes+offset+length,keys->used-offset-length);
        keys->used-=length;
        keys->count=keep;
    }
}

bool config_chord(const char *s,size_t len,unsigned *out_key,unsigned *out_mods)
{
    if (!len || memchr(s,0,len)) return false;
    char chord[80];
    if (len>=sizeof chord) return false;
    for (size_t i=0;i<len;++i)
        chord[i]=(s[i]>='a' && s[i]<='z') ? s[i]-32 : s[i];
    chord[len]=0;
    char *part=chord,*plus;
    unsigned mods=0,key=0;
    while ((plus=strchr(part,'+'))) {
        *plus=0;
        unsigned bit=!strcmp(part,"SHIFT") ? 1 :
            (!strcmp(part,"ALT") || !strcmp(part,"MOD1")) ? 2 :
            !strcmp(part,"CONTROL") ? 4 :
            (!strcmp(part,"SUPER") || !strcmp(part,"MOD4")) ? 8 : 0;
        if (!bit || (mods & bit)) return false;
        mods|=bit;
        part=plus+1;
    }
    key=config_key(part,&mods);
    if (!key || ((mods&2) && (key==115 || key==9 || key==27))) return false;
    *out_key=key;
    *out_mods=mods;
    return true;
}

static bool bind_shortcuts(termole_shortcuts *keys,unsigned action,const char *s,const char *encoded)
{
    termole_shortcuts next=*keys;
    unsigned length=0;
    if (encoded) {
        char bytes[TERMOLE_TEXT_BYTES];
        if (!decode_binding(encoded,bytes,&length)) return false;
        remove_text(&next,bytes,length);
        if (strcmp(s,"none")) {
            if (next.used+length>sizeof next.bytes) return false;
            memcpy(next.bytes+next.used,bytes,length);
            next.used+=length;
        }
    } else {
        if (!termole_target_action(action)) next.replaced|=action;
        for (int m=0;m<16;++m) for (int k=0;k<TERMOLE_SHORTCUT_COUNT;++k) {
            uint32_t *entry=&next.assigned[m][k];
            if (*entry==ACTION_MAXIMIZE || *entry==ACTION_MINIMIZE) {
                if (*entry==action) *entry=0;
                continue;
            }
            if (termole_regex_action(*entry)) continue;
            if (termole_pipe_action(*entry)) {
                if (termole_pipe_action(action) && !termole_pipe_offset(action) &&
                    termole_pipe_source(*entry)==termole_pipe_source(action)) *entry=0;
            } else if (!termole_target_action(action)) *entry&=~action;
        }
    }
    bool any=false;
    if (!strcmp(s,"none")) { *keys=next; return true; }
    while (*s) {
        s+=strspn(s," \t");
        if (!*s) break;
        size_t len=strcspn(s," \t");
        unsigned key,mods;
        if (!config_chord(s,len,&key,&mods)) return false;
        s+=len;
        if (encoded) {
            if (next.count>=TERMOLE_TEXT_CHORDS) return false;
            next.text[next.count++]=(termole_text_binding){key,mods,next.used-length,length};
        } else {
            unsigned old=next.assigned[mods][key];
            if (old && (termole_target_action(old) || termole_target_action(action) || (old&action))) return false;
            next.assigned[mods][key]|=action;
        }
        any=true;
    }
    if (any) *keys=next;
    return any;
}

static bool bind_mode(termole_shortcuts *keys,bool url,const char *key,const char *s)
{
    static const char *const names[]={NULL,
        [MODE_CANCEL]="cancel",
        [MODE_COMMIT]="commit",
        [MODE_FIND_PREV]="find-prev",
        [MODE_FIND_NEXT]="find-next",
        [MODE_CURSOR_LEFT]="cursor-left",
        [MODE_CURSOR_RIGHT]="cursor-right",
        [MODE_CURSOR_HOME]="cursor-home",
        [MODE_CURSOR_END]="cursor-end",
        [MODE_CURSOR_LEFT_WORD]="cursor-left-word",
        [MODE_CURSOR_RIGHT_WORD]="cursor-right-word",
        [MODE_DELETE_PREV]="delete-prev",
        [MODE_DELETE_NEXT]="delete-next",
        [MODE_DELETE_PREV_WORD]="delete-prev-word",
        [MODE_DELETE_NEXT_WORD]="delete-next-word",
        [MODE_DELETE_TO_START]="delete-to-start",
        [MODE_DELETE_TO_END]="delete-to-end",
        [MODE_EXTEND_CHAR]="extend-char",
        [MODE_EXTEND_BACKWARD_CHAR]="extend-backward-char",
        [MODE_EXTEND_TO_WORD_BOUNDARY]="extend-to-word-boundary",
        [MODE_EXTEND_BACKWARD_TO_WORD_BOUNDARY]="extend-backward-to-word-boundary",
        [MODE_EXTEND_TO_NEXT_WHITESPACE]="extend-to-next-whitespace",
        [MODE_EXTEND_BACKWARD_TO_NEXT_WHITESPACE]="extend-backward-to-next-whitespace",
        [MODE_EXTEND_LINE_UP]="extend-line-up",
        [MODE_EXTEND_LINE_DOWN]="extend-line-down",
        [MODE_CLIPBOARD_PASTE]="clipboard-paste",
        [MODE_PRIMARY_PASTE]="primary-paste",
        [MODE_UNICODE_INPUT]="unicode-input",
        [MODE_SCROLLBACK_UP_PAGE]="scrollback-up-page",
        [MODE_SCROLLBACK_DOWN_PAGE]="scrollback-down-page",
        [MODE_SCROLLBACK_UP_HALF_PAGE]="scrollback-up-half-page",
        [MODE_SCROLLBACK_DOWN_HALF_PAGE]="scrollback-down-half-page",
        [MODE_SCROLLBACK_UP_LINE]="scrollback-up-line",
        [MODE_SCROLLBACK_DOWN_LINE]="scrollback-down-line",
        [MODE_SCROLLBACK_HOME]="scrollback-home",
        [MODE_SCROLLBACK_END]="scrollback-end",
        [MODE_URL_CANCEL]="cancel",
        [MODE_URL_TOGGLE_URL_VISIBLE]="toggle-url-visible",
    };
    unsigned op=url ? MODE_URL_CANCEL : 1;
    const unsigned end=url ? sizeof names/sizeof *names : MODE_URL_CANCEL;
    while (op<end && strcmp(key,names[op])) ++op;
    if (op==end) return false;
    termole_mode_keys next=keys->modes;
    next.replaced|=UINT64_C(1)<<op;
    next.count=0;
    for (unsigned i=0;i<keys->modes.count;++i)
        if (keys->modes.bindings[i].op!=op) next.bindings[next.count++]=keys->modes.bindings[i];
    if (strcmp(s,"none")) {
        const unsigned before=next.count;
        while (*s) {
            s+=strspn(s," \t");
            if (!*s) break;
            size_t len=strcspn(s," \t");
            unsigned code,mods;
            if (next.count>=sizeof next.bindings/sizeof *next.bindings ||
                !config_chord(s,len,&code,&mods)) return false;
            next.bindings[next.count++]=(termole_mode_binding){code,mods,op};
            s+=len;
        }
        if (next.count==before) return false;
    }
    keys->modes=next;
    return true;
}

bool config_valid_settings(const startup_config *cfg)
{
    grid_layout checked;
    if (!grid_scale(cfg->layout,96,&checked)) return false;
    if (cfg->render_upper_ns && cfg->render_lower_ns>=cfg->render_upper_ns) {
        app_log(APP_ERROR,"termen: delayed-render-lower must be below delayed-render-upper when enabled\n");
        return false;
    }
    for (unsigned i=0;i<cfg->rules.count;i++)
        if (cfg->rules.entries[i].launch && !cfg->rules.entries[i].pattern) return false;
    return config_valid_shortcuts(cfg);
}

bool config_valid_shortcuts(const startup_config *cfg)
{
    for (unsigned i=0;i<cfg->mouse.count;++i) {
        const mouse_binding *b=&cfg->mouse.entries[i];
        if (termole_regex_action(b->action) && !regex_bound_valid(&cfg->rules,b->action)) return false;
        if (b->mods&cfg->mouse.reserved) {
            app_log(APP_ERROR,"termen: reserved mouse modifier\n");
            return false;
        }
        for (unsigned j=0;j<i;++j) {
            const mouse_binding *other=&cfg->mouse.entries[j];
            if (b->button==other->button && b->mods==other->mods && b->count==other->count) {
                app_log(APP_ERROR,"termen: duplicate mouse binding\n");
                return false;
            }
        }
    }
    for (unsigned m=0;m<16;++m) for (unsigned k=0;k<TERMOLE_SHORTCUT_COUNT;++k) {
        unsigned a=termole_bound_action(&cfg->shortcuts,k,m);
        if (!a) continue;
        if (termole_regex_action(a) && !regex_bound_valid(&cfg->rules,a)) return false;
        if (!termole_target_action(a) && (a & (a-1))) {
            app_log(APP_ERROR,"termen: conflicting key bindings\n");
            return false;
        }
    }
    const termole_shortcuts *keys=&cfg->shortcuts;
    for (unsigned i=0;i<keys->modes.count;++i) {
        const termole_mode_binding *b=&keys->modes.bindings[i];
        if (termole_mode_lookup(keys,b->op>=MODE_URL_CANCEL,b->key,b->mods)<0) {
            app_log(APP_ERROR,"termen: conflicting modal key bindings\n");
            return false;
        }
    }
    for (unsigned i=0;i<keys->count;++i) {
        const termole_text_binding *b=&keys->text[i];
        if (termole_bound_action(keys,b->key,b->mods) ||
            termole_shortcut(keys,b->key,b->mods)!=TERMOLE_TEXT_ACTION+i) {
            app_log(APP_ERROR,"termen: conflicting text binding\n");
            return false;
        }
    }
    return true;
}

static int pipe_source(const char *key)
{
    static const char *const names[]={"pipe-visible","pipe-scrollback","pipe-selected","pipe-command-output"};
    for (int i=0;i<4;++i) if (!strcmp(key,names[i])) return i;
    return -1;
}

static int regex_kind(const char *key)
{
    if (!strcmp(key,"regex-copy")) return 0;
    if (!strcmp(key,"regex-launch")) return 1;
    return -1;
}

static bool add_mouse(mouse_bindings *map,unsigned action,const char *list);

static bool regex_targets(startup_config *cfg,int launch,bool mouse,const char *const *items,size_t count)
{
    if (count>TERMOLE_PIPE_TARGETS) return false;
    termole_shortcuts keys=cfg->shortcuts;
    mouse_bindings map=cfg->mouse;
    if (mouse) {
        unsigned kept=0;
        for (unsigned i=0;i<map.count;i++) {
            mouse_binding b=map.entries[i];
            if (!termole_regex_action(b.action) || termole_regex_launch(b.action)!=launch)
                map.entries[kept++]=b;
        }
        map.count=kept;
    } else {
        for (int m=0;m<16;m++) for (int k=0;k<TERMOLE_SHORTCUT_COUNT;k++) {
            uint32_t *a=&keys.assigned[m][k];
            if (termole_regex_action(*a) && termole_regex_launch(*a)==launch) *a=0;
        }
    }
    regex_rules rules=cfg->rules;
    for (size_t i=0;i<count;i++) {
        const char *s=items[i],*end=strchr(s,']');
        if (*s!='[' || !end || (end[1]!=' ' && end[1]!='\t')) return false;
        int index=rule_index(&rules,s+1,(size_t)(end-s-1));
        if (index<0) return false;
        unsigned action=TERMOLE_REGEX_BASE+2*index+launch;
        const char *bindings=end+1+strspn(end+1," \t");
        if (!strcmp(bindings,"none")) return false;
        if (mouse ? !add_mouse(&map,action,bindings) : !bind_shortcuts(&keys,action,bindings,NULL)) return false;
    }
    cfg->rules=rules;
    cfg->shortcuts=keys;
    cfg->mouse=map;
    return true;
}

bool config_pipe_targets(startup_config *cfg,const char *key,const char *const *items,size_t count)
{
    int kind=regex_kind(key);
    if (kind>=0) return count && regex_targets(cfg,kind,false,items,count);
    int source=pipe_source(key);
    if (source<0 || !count || count>TERMOLE_PIPE_TARGETS) return false;
    termole_shortcuts next=cfg->shortcuts;
    char commands[TERMOLE_PIPE_BYTES]={0};
    size_t used=0;
    for (size_t i=0;i<count;++i) {
        const char *s=items[i];
        const char *end=strrchr(s,']');
        if (*s!='[' || !end || (end[1]!=' ' && end[1]!='\t')) return false;
        const char *keys=end+1+strspn(end+1," \t");
        ++s;
        s+=strspn(s," \t");
        while (end>s && (end[-1]==' ' || end[-1]=='\t')) --end;
        size_t n=(size_t)(end-s);
        if (!n || n>=sizeof commands-used || !strcmp(keys,"none") ||
            !bind_shortcuts(&next,ACTION_PIPE_VISIBLE+source+4*used,keys,NULL)) return false;
        memcpy(commands+used,s,n);
        used+=n+1;
    }
    memcpy(cfg->pipe_command[source],commands,sizeof commands);
    cfg->shortcuts=next;
    return true;
}

static unsigned named_action(const char *key);

static bool bind_function(startup_config *cfg, const char *key, const char *s)
{
    int kind=regex_kind(key);
    if (kind>=0) return regex_targets(cfg,kind,false,&s,strcmp(s,"none")!=0);
    int source=pipe_source(key);
    if (source>=0) {
        if (strcmp(s,"none")) return config_pipe_targets(cfg,key,&s,1);
        memset(cfg->pipe_command[source],0,sizeof cfg->pipe_command[source]);
        return bind_shortcuts(&cfg->shortcuts,ACTION_PIPE_VISIBLE+source,s,NULL);
    }
    unsigned action=named_action(key);
    return action && bind_shortcuts(&cfg->shortcuts,action,s,NULL);
}

static unsigned named_action(const char *key)
{
    static const struct { const char *key; unsigned action; } bindings[]={
        {"clipboard-copy",TERMOLE_SHORTCUT_COPY},{"clipboard-paste",TERMOLE_SHORTCUT_PASTE},
        {"primary-paste",TERMOLE_SHORTCUT_PRIMARY},{"color-theme-toggle",ACTION_THEME_TOGGLE},
        {"color-theme-switch-dark",ACTION_THEME_DARK},{"color-theme-switch-light",ACTION_THEME_LIGHT},
        {"maximize",ACTION_MAXIMIZE},{"minimize",ACTION_MINIMIZE},
        {"fullscreen",ACTION_FULLSCREEN},{"spawn-terminal",ACTION_SPAWN_TERMINAL},{"unicode-input",ACTION_UNICODE_INPUT},
        {"show-urls-launch",ACTION_URL_LAUNCH},{"show-urls-copy",ACTION_URL_COPY},
        {"show-urls-persistent",ACTION_URL_PERSISTENT},{"search-start",ACTION_SEARCH_START},
        {"noop",ACTION_NOOP},{"quit",ACTION_QUIT},{"reload-config",ACTION_RELOAD},
        {"scrollback-up-page",ACTION_SCROLL_UP_PAGE},
        {"scrollback-down-page",ACTION_SCROLL_DOWN_PAGE},
        {"scrollback-up-half-page",ACTION_SCROLL_UP_HALF_PAGE},
        {"scrollback-down-half-page",ACTION_SCROLL_DOWN_HALF_PAGE},
        {"scrollback-up-line",ACTION_SCROLL_UP_LINE},
        {"scrollback-down-line",ACTION_SCROLL_DOWN_LINE},
        {"scrollback-home",ACTION_SCROLL_HOME},
        {"scrollback-end",ACTION_SCROLL_END},
        {"font-increase",ACTION_FONT_INCREASE},{"font-decrease",ACTION_FONT_DECREASE},{"font-reset",ACTION_FONT_RESET},
        {"prompt-prev",ACTION_PROMPT_PREV},{"prompt-next",ACTION_PROMPT_NEXT}
    };
    for (size_t i=0;i<sizeof bindings/sizeof *bindings;++i)
        if (!strcmp(key,bindings[i].key)) return bindings[i].action;
    return 0;
}

static bool mouse_mods(const char *text,size_t length,unsigned *mods)
{
    char chord[80];
    if (!length || length>sizeof chord-3) return false;
    memcpy(chord,text,length);
    memcpy(chord+length,"+A",3);
    unsigned key;
    return config_chord(chord,length+2,&key,mods);
}

static bool add_mouse(mouse_bindings *map,unsigned action,const char *list)
{
    static const struct { const char *name; unsigned code; } buttons[]={
        {"BTN_LEFT",0},{"BTN_MIDDLE",1},{"BTN_RIGHT",2},{"BTN_SIDE",128},{"BTN_EXTRA",129},
        {"BTN_WHEEL_BACK",64},{"BTN_WHEEL_FORWARD",65},{"BTN_WHEEL_LEFT",66},{"BTN_WHEEL_RIGHT",67}
    };
    unsigned start=map->count;
    while (*list) {
        list+=strspn(list," \t");
        if (!*list) break;
        size_t n=strcspn(list," \t");
        char combo[96];
        if (n>=sizeof combo || map->count>=sizeof map->entries/sizeof *map->entries) return false;
        memcpy(combo,list,n);
        combo[n]=0;
        list+=n;
        char *name=strrchr(combo,'+');
        unsigned mods=0,clicks=1;
        if (name) {
            if (!mouse_mods(combo,(size_t)(name-combo),&mods)) return false;
            ++name;
        } else name=combo;
        char *suffix=strchr(name,'-');
        if (suffix) {
            *suffix++=0;
            const char *p=suffix;
            if (!number(&p,&clicks) || *p || !clicks || clicks>255) return false;
        }
        unsigned i=0;
        while (i<sizeof buttons/sizeof *buttons && strcmp(name,buttons[i].name)) ++i;
        if (i==sizeof buttons/sizeof *buttons) return false;
        unsigned code=buttons[i].code;
        if (code>=64 && code<128 && clicks>1) return false;
        map->entries[map->count++]=(mouse_binding){action,code,mods,clicks};
    }
    return map->count>start;
}

static void clear_mouse(mouse_bindings *map,unsigned action)
{
    unsigned kept=0;
    for (unsigned i=0;i<map->count;++i) {
        mouse_binding b=map->entries[i];
        if (termole_pipe_action(action) && termole_pipe_action(b.action) &&
            termole_pipe_source(b.action)==termole_pipe_source(action)) continue;
        if (b.action!=action) map->entries[kept++]=b;
    }
    map->count=kept;
}

bool config_mouse_targets(startup_config *cfg,const char *key,const char *const *items,size_t count)
{
    int kind=regex_kind(key);
    if (kind>=0) return count && regex_targets(cfg,kind,true,items,count);
    int source=pipe_source(key);
    if (source<0 || !count || count>TERMOLE_PIPE_TARGETS) return false;
    mouse_bindings map=cfg->mouse;
    clear_mouse(&map,TERMOLE_MOUSE_PIPE+source);
    unsigned first=map.count;
    char commands[TERMOLE_PIPE_BYTES]={0};
    size_t used=0;
    for (size_t i=0;i<count;++i) {
        const char *s=items[i],*end=strrchr(s,']');
        if (*s!='[' || !end || (end[1]!=' ' && end[1]!='\t')) return false;
        const char *buttons=end+1;
        ++s;
        s+=strspn(s," \t");
        while (end>s && (end[-1]==' ' || end[-1]=='\t')) --end;
        size_t n=end-s;
        if (!n || n>=sizeof commands-used ||
            !add_mouse(&map,TERMOLE_MOUSE_PIPE+source+4*used,buttons)) return false;
        memcpy(commands+used,s,n);
        used+=n+1;
    }
    for (unsigned i=first;i<map.count;++i) {
        const mouse_binding *a=&map.entries[i];
        for (unsigned j=first;j<i;++j) {
            const mouse_binding *b=&map.entries[j];
            if (a->button==b->button && a->mods==b->mods && a->count==b->count) return false;
        }
    }
    cfg->mouse=map;
    memcpy(cfg->mouse_command[source],commands,sizeof commands);
    return true;
}

static bool bind_mouse(startup_config *cfg,const char *key,const char *value)
{
    static const struct { const char *name; unsigned action; } local[]={
        {"select-begin",MOUSE_BEGIN},{"select-begin-block",MOUSE_BLOCK},
        {"select-word",MOUSE_WORD},{"select-word-whitespace",MOUSE_TOKEN},
        {"select-quote",MOUSE_QUOTE},{"select-row",MOUSE_ROW},
        {"select-extend",MOUSE_EXTEND},{"select-extend-character-wise",MOUSE_EXTEND_CELL},
        {"scrollback-up-mouse",MOUSE_UP},{"scrollback-down-mouse",MOUSE_DOWN},
        {"maximize",MOUSE_MAXIMIZE},{"minimize",MOUSE_MINIMIZE}
    };
    bool none=!strcmp(value,"none");
    int kind=regex_kind(key);
    if (kind>=0) return regex_targets(cfg,kind,true,&value,!none);
    if (!strcmp(key,"selection-override-modifiers")) {
        unsigned mods=0;
        if (!none && !mouse_mods(value,strlen(value),&mods)) return false;
        cfg->mouse.reserved=mods;
        return true;
    }
    int source=pipe_source(key);
    if (source>=0) {
        if (!none) return config_mouse_targets(cfg,key,&value,1);
        clear_mouse(&cfg->mouse,TERMOLE_MOUSE_PIPE+source);
        memset(cfg->mouse_command[source],0,sizeof cfg->mouse_command[source]);
        return true;
    }
    unsigned action=named_action(key);
    for (unsigned i=0;i<sizeof local/sizeof *local;++i)
        if (!strcmp(key,local[i].name)) action=local[i].action;
    if (!action) return false;
    mouse_bindings map=cfg->mouse;
    clear_mouse(&map,action);
    if (!none && !add_mouse(&map,action,value)) return false;
    cfg->mouse=map;
    return true;
}

static bool import_path(startup_config *out, const char *text);

static bool thickness(termole_style *style, const char *key, double size, bool points)
{
    if (!(size > 0 && size <= 32767) || (float)size == 0) return false;
    if (!strcmp(key,"beam-thickness")) {
        style->beam = (float)size;
        style->beam_points = points;
    } else {
        style->underline_thickness = (float)size;
        style->underline_points = points;
    }
    return true;
}

bool config_frame_number(startup_config *cfg,const char *key,double value)
{
    if (!(value>=0 && value<=INT16_MAX) || value!=(uint16_t)value) return false;
    if (!strcmp(key,"border-width")) cfg->layout.border.width=(uint16_t)value;
    else {
        if (!strcmp(key,"size")) cfg->layout.caption=(uint16_t)value;
        else if (!strcmp(key,"button-width")) cfg->layout.button=(uint16_t)value;
        else return false;
        cfg->layout.custom_caption=true;
    }
    return true;
}

bool config_assign_bool(startup_config *cfg,const char *key,bool value)
{
    if (!strcmp(key,"colors.blur")) cfg->effect.blur=value;
    else if (!strcmp(key,"main.uppercase-regex-insert")) cfg->style.insert_uppercase=value;
    else if (!strcmp(key,"csd.hide-when-maximized")) cfg->layout.hide_maximized=value;
    else if (!strcmp(key,"csd.double-click-to-maximize")) cfg->double_click_maximize=value;
#ifdef _WIN32
    else if (!strcmp(key,"main.center")) cfg->center=value;
#endif
    else if (!strcmp(key,"main.login-shell")) cfg->login_shell=value;
    else if (!strcmp(key,"main.locked-title")) cfg->locked_title=value;
    else if (!strcmp(key,"tweak.sixel")) cfg->disable_sixel=!value;
    else if (!strcmp(key,"tweak.overflowing-glyphs")) cfg->face_sizes.clip_glyphs=!value;
    else if (!strcmp(key,"tweak.damage-whole-window")) cfg->face_sizes.damage_whole_window=value;
    else if (!strcmp(key,"tweak.font-monospace-warn")) cfg->face_sizes.suppress_width_warning=!value;
    else if (!strcmp(key,"main.box-drawings-uses-font-glyphs")) cfg->face_sizes.box_font=value;
    else if (!strcmp(key,"tweak.box-drawing-solid-shades")) cfg->face_sizes.box_pattern=!value;
    else if (!strcmp(key,"main.gamma-correct-blending")) cfg->face_sizes.gamma_correct=value;
    else if (!strcmp(key,"main.dpi-aware")) cfg->face_sizes.dpi_aware=value;
    else if (!strcmp(key,"main.resize-by-cells")) cfg->layout.snap=value;
    else if (!strcmp(key,"mouse.hide-when-typing")) cfg->hide_when_typing=value;
    else if (!strcmp(key,"mouse.alternate-scroll-mode")) cfg->disable_alternate_scroll=!value;
    else if (!strcmp(key,"bell.system")) cfg->disable_bell_system=!value;
    else if (!strcmp(key,"bell.visual")) cfg->bell_visual=value;
    else if (!strcmp(key,"bell.urgent")) cfg->bell_urgent=value;
    else if (!strcmp(key,"bell.notify")) cfg->bell_notify=value;
    else if (!strcmp(key,"bell.command-focused")) cfg->bell_command_focused=value;
    else if (!strcmp(key,"desktop-notifications.enabled")) cfg->disable_notifications=!value;
    else if (!strcmp(key,"desktop-notifications.inhibit-when-focused")) cfg->allow_focused_notifications=!value;
    else return false;
    return true;
}

static bool parse_padding(const char *s, grid_layout *layout)
{
    grid_layout p = *layout;
    p.align=GRID_START;
    s += strspn(s, " \t");
    uint16_t *side[] = {&p.left, &p.top, &p.right, &p.bottom};
    int count = 0;
    for (;;) {
        if (count == 4 || *s < '0' || *s > '9') return false;
        unsigned n = 0;
        do {
            n = n * 10 + (*s++ - '0');
            if (n > INT16_MAX) return false;
        } while (*s >= '0' && *s <= '9');
        *side[count++] = (uint16_t)n;
        if (*s != 'x') break;
        ++s;
    }
    if (count == 2) { p.right = p.left; p.bottom = p.top; }
    else if (count != 4) return false;
    if (*s && *s != ' ' && *s != '\t') return false;
    s += strspn(s, " \t");
    if (*s) {
        char mode[48];
        size_t len = strcspn(s, " \t");
        if (len >= sizeof mode || s[len + strspn(s + len, " \t")]) return false;
        for (size_t i = 0; i < len; ++i)
            mode[i] = s[i] >= 'A' && s[i] <= 'Z' ? s[i] + ('a' - 'A') : s[i];
        mode[len] = 0;
        if (!strcmp(mode, "center")) p.align = GRID_CENTER;
        else if (!strcmp(mode, "center-when-fullscreen")) p.align = GRID_FULLSCREEN;
        else if (!strcmp(mode, "center-when-maximized-and-fullscreen")) p.align = GRID_MAXIMIZED;
        else return false;
    }
    *layout = p;
    return true;
}

static bool font_length(termole_font_layout *layout,const char *key,double n,bool pixels)
{
    if (!(n>=-32767 && n<=32767)) return false;
    termole_length value={n,pixels,1};
    if (!strcmp(key,"letter-spacing")) layout->spacing=value;
    else if (!strcmp(key,"horizontal-letter-offset")) layout->x=value;
    else if (!strcmp(key,"vertical-letter-offset")) layout->y=value;
    else if (!strcmp(key,"underline-offset")) layout->underline_offset=value;
    else if (n<=0) return false;
    else if (!strcmp(key,"line-height")) layout->line_height=value;
    else if (!strcmp(key,"underline-thickness")) layout->underline=value;
    else if (!strcmp(key,"strikeout-thickness")) layout->strike=value;
    else return false;
    return true;
}

// A single character axis overrides pixels and preserves the other axis.
void config_grid(startup_config *cfg,unsigned columns,unsigned rows)
{
    if (!columns && !rows) return;
    cfg->client_width=cfg->client_height=0;
    if (columns) cfg->columns=(uint16_t)columns;
    if (rows) cfg->rows=(uint16_t)rows;
}

bool config_assign(startup_config *c, const char *section, const char *key, const char *s)
{
    if (!strncmp(section,"regex:",6)) return set_rule(&c->rules,section+6,key,s);
    bool term = !strcmp(section, "main") && !strcmp(key, "term");
    if (term || !strcmp(section, "environment")) {
        if (term) {
            if (!*s) return false;
            key = "TERM";
        } else if (!*key || strchr(key, '=') ||
                   (strlen(key) == 4 && (key[0] == 'T' || key[0] == 't') &&
                    (key[1] == 'E' || key[1] == 'e') && (key[2] == 'R' || key[2] == 'r') &&
                    (key[3] == 'M' || key[3] == 'm'))) return false;
        size_t name = strlen(key), value = strlen(s);
        if (name + value + 2 > sizeof c->child_env - c->child_env_used) return false;
        char *entry = c->child_env + c->child_env_used;
        memcpy(entry, key, name);
        entry[name] = '=';
        memcpy(entry + name + 1, s, value + 1);
        c->child_env_used += name + value + 2;
        ++c->child_env_count;
        return true;
    }
    if (!strcmp(section,"main") && *s && strspn(s,"+-0123456789.eE")>0) {
        char *end;
        double n=strtod(s,&end);
        if (end!=s && !strcmp(end,"px") && font_length(&c->face_sizes.layout,key,n,true)) return true;
    }
    if (!strcmp(section,"main") && !strcmp(key,"font-size-adjustment")) {
        char *end;
        double value=strtod(s,&end);
        return end!=s && config_font_step(c,value,end);
    }
    if (!strcmp(section,"bell") && !strcmp(key,"command")) {
        if (strlen(s)>=sizeof c->bell_command) return false;
        strcpy(c->bell_command,s);
        return true;
    }
    if (!strcmp(section,"desktop-notifications")) {
        char *dest;
        enum notice_template kind;
        if (!strcmp(key,"command")) { dest=c->notice_command; kind=NOTICE_SHOW_CMD; }
        else if (!strcmp(key,"command-action-argument")) { dest=c->notice_action; kind=NOTICE_ACTION_ARG; }
        else if (!strcmp(key,"close")) { dest=c->notice_close; kind=NOTICE_CLOSE_CMD; }
        else return false;
        if (strlen(s)>=sizeof c->notice_command || !notice_validate(s,kind)) return false;
        strcpy(dest,s);
        return true;
    }
    if (!strcmp(section,"text-bindings")) return bind_shortcuts(&c->shortcuts,0,s,key);
    if (!strcmp(section,"search-bindings")) return bind_mode(&c->shortcuts,false,key,s);
    if (!strcmp(section,"url-bindings")) return bind_mode(&c->shortcuts,true,key,s);
    if (!strcmp(section,"mouse-bindings")) return bind_mouse(c,key,s);
    if (!strcmp(section,"key-bindings")) return bind_function(c,key,s);
    termole_style *style = &c->style;
    if (!strcmp(section,"url")) {
        if (!strcmp(key,"regex")) return set_rule(&c->rules,NULL,key,s);
        if (!strcmp(key,"launch")) {
            launch_command cmd;
            if (strlen(s)>=sizeof c->url_launch || !launch_expand(&cmd,s,"${url}","https://example.invalid/")) return false;
            launch_free(&cmd);
            strcpy(c->url_launch,s);
            return true;
        }
        if (!strcmp(key,"label-letters")) return termole_parse_alphabet(s,&style->url_letters);
        if (!strcmp(key,"osc8-underline")) {
            if (strcmp(s,"always") && strcmp(s,"url-mode")) return false;
            style->osc8_always = !strcmp(s,"always");
            return true;
        }
        if (!strcmp(key,"style")) {
            static const char *const names[] = {"none","single","double","curly","dotted","dashed"};
            for (unsigned i=0; i<sizeof names/sizeof *names; ++i) {
                if (!strcmp(s,names[i])) {
                    style->url_style = (uint8_t)i;
                    return true;
                }
            }
        }
        return false;
    }
    if (!strcmp(section,"main") && !strcmp(key,"bold-text-in-bright")) {
        if (strcmp(s,"palette-based")) return false;
        style->bold_bright = 2;
        return true;
    }
    if (!strcmp(section,"security")) {
        if (strcmp(key,"osc52")) return false;
        if (!strcmp(s,"disabled")) c->osc52=OSC52_DISABLED;
        else if (!strcmp(s,"copy-enabled")) c->osc52=OSC52_COPY;
        else if (!strcmp(s,"paste-enabled")) c->osc52=OSC52_PASTE;
        else if (!strcmp(s,"enabled")) c->osc52=OSC52_ENABLED;
        else return false;
        return true;
    }
    if (!strcmp(section,"tweak") && !strcmp(key,"surface-bit-depth")) {
        if (!strcmp(s,"auto")) c->face_sizes.surface_depth=0;
        else if (!strcmp(s,"8-bit")) c->face_sizes.surface_depth=8;
        else if (!strcmp(s,"10-bit")) c->face_sizes.surface_depth=10;
        else if (!strcmp(s,"16-bit")) c->face_sizes.surface_depth=16;
        else return false;
        return true;
    }
    if (!strcmp(section,"tweak") && !strcmp(key,"scaling-filter")) {
        static const char *const names[FILTER_COUNT]={
            "lanczos3","none","nearest","bilinear","impulse","box","linear",
            "cubic","gaussian","lanczos2","lanczos3-stretched"
        };
        for (unsigned i=0;i<FILTER_COUNT;++i) if (!strcmp(names[i],s)) {
            c->face_sizes.scaling_filter=i;
            return true;
        }
        return false;
    }
    if (!strcmp(section,"tweak") && !strcmp(key,"render-timer")) {
        if (!strcmp(s,"none")) c->face_sizes.render_timer=0;
        else if (!strcmp(s,"osd")) c->face_sizes.render_timer=TERMOLE_TIMER_OSD;
        else if (!strcmp(s,"log")) c->face_sizes.render_timer=TERMOLE_TIMER_LOG;
        else if (!strcmp(s,"both")) c->face_sizes.render_timer=TERMOLE_TIMER_OSD|TERMOLE_TIMER_LOG;
        else return false;
        return true;
    }
    if (!strcmp(section, "tweak") && !strcmp(key, "grapheme-width-method")) {
        if (!strcmp(s, "double-width")) c->width_policy.method = 0;
        else if (!strcmp(s, "max")) c->width_policy.method = 1;
        else if (!strcmp(s, "wcswidth")) c->width_policy.method = 2;
        else return false;
        return true;
    }
    if (!strcmp(section,"scrollback")) {
        if (!strcmp(key,"indicator-position")) {
            if (!strcmp(s,"relative")) style->indicator_position = TERMOLE_INDICATOR_RELATIVE;
            else if (!strcmp(s,"fixed")) style->indicator_position = TERMOLE_INDICATOR_FIXED;
            else if (!strcmp(s,"none")) style->indicator_position = TERMOLE_INDICATOR_NONE;
            else return false;
            return true;
        }
        if (!strcmp(key,"indicator-format")) {
            if (strlen(s) >= sizeof style->indicator_format) return false;
            for (const unsigned char *p=(const unsigned char*)s; *p; ++p)
                if (*p < 32 || *p == 127) return false;
            strcpy(style->indicator_format,s);
            return true;
        }
    }
    if (!strcmp(section,"csd")) {
        if (!strcmp(key,"preferred")) {
            if (!strcmp(s,"none")) c->decorations=FRAME_NONE;
            else if (!strcmp(s,"client")) c->decorations=FRAME_CLIENT;
            else if (!strcmp(s,"server")) c->decorations=FRAME_SERVER;
            else return false;
            c->layout.undecorated=c->decorations==FRAME_NONE;
            return true;
        }
        if (!strcmp(key,"font")) {
            if (!parse_families(&c->caption_font,s)) return false;
            for (int i=0;i<8;i++)
                c->caption_font.faces[i].points=c->caption_font.faces[i].pixels=0;
            c->layout.custom_caption=true;
            return true;
        }
        static const char *const keys[]={"color","button-color","border-color"};
        static const char *const buttons[]={"button-minimize-color","button-maximize-color","button-close-color"};
        uint32_t rgb;
        if (strlen(s)!=6 || !rgb_value(s,&rgb)) return false;
        for (unsigned i=0;i<3;i++) {
            if (!strcmp(key,buttons[i])) {
                c->button_colors[i]=((rgb&255)<<16)|(rgb&0xff00)|(rgb>>16);
                c->layout.custom_caption=true;
                return true;
            }
            if (strcmp(key,keys[i])) continue;
            if (i==2 || (i==0 && c->frame_colors[2]==UINT32_MAX))
                c->layout.border.color=0xff000000u|rgb;
            c->frame_colors[i]=((rgb&255)<<16)|(rgb&0xff00)|(rgb>>16);
            return true;
        }
        return false;
    }
    if (!strcmp(section, "cursor")) {
        if (!strcmp(key, "style")) {
            if (!strcmp(s, "beam")) style->cursor_shape = 1;
            else if (!strcmp(s, "underline")) style->cursor_shape = 2;
            else if (!strcmp(s, "block")) style->cursor_shape = 3;
            else if (!strcmp(s, "hollow")) style->cursor_shape = 4;
            else return false;
            return true;
        }
        if (!strcmp(key,"unfocused-style")) {
            if (!strcmp(s,"none")) style->unfocused_cursor = 0;
            else if (!strcmp(s,"hollow")) style->unfocused_cursor = 1;
            else if (!strcmp(s,"unchanged")) style->unfocused_cursor = 2;
            else return false;
            return true;
        }
        if (!strcmp(key, "beam-thickness") || !strcmp(key,"underline-thickness")) {
            char *end;
            if (!*s || strspn(s,"0123456789.+-eE") != strlen(s)-2) return false;
            double size = strtod(s,&end);
            return !strcmp(end,"px") && thickness(style,key,size,false);
        }
        return false;
    }
    if (!strcmp(section, "colors")) {
        uint32_t rgb;
        if (!strcmp(key,"alpha-mode")) {
            if (!strcmp(s,"default")) c->effect.mode=ALPHA_DEFAULT;
            else if (!strcmp(s,"matching")) c->effect.mode=ALPHA_MATCHING;
            else if (!strcmp(s,"all")) c->effect.mode=ALPHA_ALL;
            else return false;
            return true;
        }
        if (!strcmp(key,"dim-blend-towards")) {
            if (strcmp(s,"black") && strcmp(s,"white")) return false;
            style->dim_white = !strcmp(s,"white");
            return true;
        }
        if (!strncmp(key,"dim",3) && strlen(key)==4) {
            if (key[3]<'0' || key[3]>'7' || !rgb_value(s,&rgb)) return false;
            unsigned index = key[3]-'0';
            style->dim_palette[index] = rgb;
            style->dim_mask |= 1u << index;
            return true;
        }
        bool match=!strcmp(key,"search-box-match"),miss=!strcmp(key,"search-box-no-match");
        if (match || miss || !strcmp(key,"jump-labels") || !strcmp(key, "cursor") || !strcmp(key, "scrollback-indicator")) {
            const char *sep = strchr(s, ' ');
            char text[8];
            if (!sep || (size_t)(sep - s) >= sizeof text) return false;
            memcpy(text, s, sep - s);
            text[sep - s] = 0;
            uint32_t bg;
            if (!rgb_value(text, &rgb) || !rgb_value(sep + 1, &bg)) return false;
            if (!strcmp(key,"cursor")) {
                style->cursor_text = rgb;
                style->cursor_color = bg;
                style->has_cursor = true;
            } else if (!strcmp(key,"jump-labels")) {
                style->jump_fg=rgb;
                style->jump_bg=bg;
                style->has_jump_colors=1;
            } else if (match || miss) {
                style->search_fg[miss]=rgb;
                style->search_bg[miss]=bg;
                style->has_search_colors[miss]=1;
            } else {
                style->indicator_fg = rgb;
                style->indicator_bg = bg;
                style->has_indicator_colors = true;
            }
            return true;
        }
        if (!rgb_value(s, &rgb)) return false;
        if (!strcmp(key,"urls")) {
            style->url_color=rgb;
            style->has_url_color=1;
            return true;
        }
        if (!strncmp(key,"sixel",5)) {
            const char *digit=key+5;
            uint16_t n;
            if (!dimension(&digit,&n) || *digit || n>=16) return false;
            c->sixel.rgb[n]=rgb;
            c->sixel.mask|=1u<<n;
            return true;
        }
        if (!strcmp(key,"flash")) {
            c->flash.rgb=rgb;
            c->flash.has_rgb=true;
            return true;
        }
        if (!strcmp(key, "selection-background")) {
            style->selection_bg = rgb;
            style->has_selection_bg = true;
            return true;
        }
        if (!strcmp(key, "selection-foreground")) {
            style->selection_fg = rgb;
            style->has_selection_fg = true;
            return true;
        }
        bool bright = !strncmp(key, "bright", 6);
        if (bright || !strncmp(key, "regular", 7) || (*key >= '0' && *key <= '9')) {
            unsigned slot;
            if (*key >= '0' && *key <= '9') {
                uint16_t n;
                if (!dimension(&key, &n) || *key || n > 255) return false;
                slot = n;
            } else {
                const char *digit = key + (bright ? 6 : 7);
                if (*digit < '0' || *digit > '7' || digit[1]) return false;
                slot = *digit - '0' + (bright ? 8 : 0);
            }
            style->palette[slot] = rgb;
            style->palette_mask[slot/32] |= 1u << (slot%32);
            return true;
        }
        if (!strcmp(key, "foreground")) {
            c->foreground = rgb;
            c->has_foreground = true;
        } else if (!strcmp(key, "background")) {
            c->background = rgb;
            c->has_background = true;
        } else return false;
        return true;
    }
    if (strcmp(section, "main")) return false;
    if (!strcmp(key, "include")) return import_path(c, s);
    if (!strcmp(key, "pad")) {
        if (!parse_padding(s, &c->layout)) return false;
        style->pad_x = c->layout.left;
        style->pad_y = c->layout.top;
        return true;
    }
    if (!strcmp(key, "selection-target")) {
        if (!strcmp(s,"none")) c->selection_target=TERMOLE_SELECTION_NONE;
        else if (!strcmp(s,"primary")) c->selection_target=TERMOLE_SELECTION_PRIMARY;
        else if (!strcmp(s,"clipboard")) c->selection_target=TERMOLE_SELECTION_CLIPBOARD;
        else if (!strcmp(s,"both")) c->selection_target=TERMOLE_SELECTION_BOTH;
        else return false;
        return true;
    }
    if (!strcmp(key, "word-delimiters")) {
        if (strlen(s) >= sizeof(c->word_delimiters)) return false;
        strcpy(c->word_delimiters,s);
        c->has_word_delimiters = true;
        return true;
    }
    if (!strcmp(key,"font")) return parse_font(c,s,0);
    if (!strcmp(key,"font-bold")) return parse_font(c,s,1);
    if (!strcmp(key,"font-italic")) return parse_font(c,s,2);
    if (!strcmp(key,"font-bold-italic")) return parse_font(c,s,3);
    if (!strcmp(key,"working-directory")) {
#ifdef _WIN32
        if (!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,-1,c->directory,ARRAYSIZE(c->directory))) return false;
#else
        if (strlen(s)>=sizeof c->directory) return false;
        strcpy(c->directory,s);
#endif
        c->has_directory=c->directory_pending=true;
        return true;
    }
    if (!strcmp(key, "shell")) {
        if (!*s || strlen(s) >= sizeof(c->shell)) return false;
        strcpy(c->shell, s);
        return true;
    }
    if (!strcmp(key, "app-id")) {
        if (!termole_valid_app_id(s,strlen(s))) return false;
        strcpy(c->app_id,s);
        return true;
    }
    if (!strcmp(key, "title")) {
        if (strlen(s) >= sizeof(c->title)) return false;
        strcpy(c->title, s);
        c->has_title = true;
        return true;
    }
#ifdef _WIN32
    if (!strcmp(key,"opacity")) {
        const cli_range *range=window_range(OPT_OPACITY);
        unsigned value;
        if (!positive_number(&s,&value,range->high) || *s || value<range->low) return false;
        c->opacity=value;
        return true;
    }
#endif
    if (!strcmp(key,"initial-window-mode")) {
        if (!strcmp(s,"windowed")) c->initial_mode=START_WINDOWED;
        else if (!strcmp(s,"maximized")) c->initial_mode=START_MAXIMIZED;
        else if (!strcmp(s,"fullscreen")) c->initial_mode=START_FULLSCREEN;
        else return false;
        return true;
    }
    bool pixels = !strcmp(key,"initial-window-size-pixels");
    if (pixels || !strcmp(key, "initial-window-size-chars")) {
        unsigned w, h, limit=config_dimension_limit(pixels);
        if (!positive_number(&s,&w,limit) || *s++ != 'x' || !positive_number(&s,&h,limit) || *s) return false;
        if (pixels) {
            c->client_width=(uint16_t)w;
            c->client_height=(uint16_t)h;
            c->columns=defaults.columns;
            c->rows=defaults.rows;
        } else config_grid(c,w,h);
        return true;
    }
    return false;
}

/* Recognize settings from older themes separately from misspelled keys.
   They must not prevent launching a program during the migration. */
#ifdef _WIN32
#define PATH_TEXT(s) L##s
#define path_env _wgetenv
#define path_len wcslen
bool config_path_absolute(const wchar_t *p)
{
    if (!p || !*p) return false;
    return ((p[0] == L'\\' || p[0] == L'/') && (p[1] == L'\\' || p[1] == L'/') &&
            p[2] && p[2] != L'\\' && p[2] != L'/') ||
           (((p[0] >= 'a' && p[0] <= 'z') || (p[0] >= 'A' && p[0] <= 'Z')) &&
            p[1] == ':' && (p[2] == '/' || p[2] == L'\\'));
}
#else
#define PATH_TEXT(s) s
#define path_env getenv
#define path_len strlen
bool config_path_absolute(const char *p) { return p && *p == '/'; }
#endif

enum { MAX_FILES = CONFIG_MAX_FILES, MAX_DEPTH = 16, FILE_LIMIT = 1024 * 1024 };
static config_char *include_file_name(const char *text)
{
    const config_char *home = PATH_TEXT("");
    if (text[0] == '~' && (text[1] == '/' || text[1] == '\\')) {
        home = path_env(PATH_TEXT("HOME"));
        if (!config_path_absolute(home)) home = path_env(PATH_TEXT("USERPROFILE"));
        if (!config_path_absolute(home)) return NULL;
        ++text;
    }
    size_t prefix = path_len(home);
    size_t length = strlen(text) + 1;
    config_char *path = malloc((prefix + length) * sizeof(*path));
    if (!path) return NULL;
    memcpy(path, home, prefix * sizeof(*home));
#ifdef _WIN32
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, path + prefix, (int)length)) {
        free(path);
        return NULL;
    }
#else
    memcpy(path + prefix, text, length);
#endif
    if (config_path_absolute(path)) return path;
    free(path);
    return NULL;
}

static bool import_lua(startup_config *out,const char *const *paths,size_t count);

/* Resolve now, but load only when a confirmation is requested. Missing
 * scripts can still use the native prompt. The declaring file may be an include. */
static bool confirmation_path(startup_config *cfg,const char *source,const char *key,const char *value)
{
    unsigned kind=0;
    while (kind<CONFIRM_COUNT && strcmp(confirmation_name(kind),key)) ++kind;
    if (kind==CONFIRM_COUNT || !source || !value || !*value) return false;
    config_char *out=cfg->confirmations[kind];
    size_t cap=sizeof cfg->confirmations[kind]/sizeof(*out);
    const char *slash=strrchr(source,'/');
    if (!slash) return false;
    size_t prefix=(size_t)(slash-source)+1;
#ifdef _WIN32
    wchar_t path[4096];
    if (!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value,-1,path,ARRAYSIZE(path))) return false;
    for (wchar_t *p=path;*p;p++) if (*p==L'/') *p=L'\\';
    if (config_path_absolute(path)) return _wfullpath(out,path,cap)!=NULL;
    if (path[0]==L'\\' || path[1]==L':') return false;
    /* script_path uses the final handle spelling, including the device prefix. */
    bool unc=!strncmp(source,"//?/UNC/",8);
    size_t skip=unc ? 8 : !strncmp(source,"//?/",4) ? 4 : 0;
    wchar_t joined[4096]={L'\\',L'\\'};
    int offset=unc ? 2 : 0;
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,source+skip,(int)(prefix-skip),
                              joined+offset,(int)ARRAYSIZE(joined)-offset);
    if (!n || offset+n+wcslen(path)>=ARRAYSIZE(joined)) return false;
    wcscpy(joined+offset+n,path);
    return _wfullpath(out,joined,cap)!=NULL && config_path_absolute(out);
#else
    if (config_path_absolute(value)) prefix=0;
    if (prefix+strlen(value)>=cap) return false;
    memcpy(out,source,prefix);
    strcpy(out+prefix,value);
    return config_path_absolute(out);
#endif
}

/* The loader and override path both own an unpublished candidate. */
enum scalar_kind { OPTION_BOOL, OPTION_INTEGER, OPTION_NUMBER };

static bool assign_scalar(startup_config *next, const char *section, const char *key,
                          enum scalar_kind kind, double number)
{
    bool numeric = kind != OPTION_BOOL;
    bool integer = kind == OPTION_INTEGER;
    bool flag = number != 0;
    if (!isfinite(number)) return false;
    if (numeric && !strcmp(section,"main") && !strcmp(key,"opacity") && number>=0.1 && number<=1) {
#ifdef _WIN32
        next->opacity=(unsigned)(number*100+0.5);
#else
        next->effect.alpha=(float)number;
        next->effect.specified=true;
#endif
        return true;
    }
    if (numeric && !strcmp(section,"main") && !strcmp(key,"font-size")) {
        double pixels = number * 4 / 3;
        if (pixels < 6 || pixels > 96) return false;
        next->points = (unsigned)(number + 0.5);
        next->pixels = (unsigned)(pixels + 0.5);
        next->face_sizes.lists[0].faces[0].points = number;
        next->face_sizes.lists[0].faces[0].pixels = 0;
        return true;
    }
#ifdef _WIN32
    if (!strcmp(section,"main") && !strcmp(key,"opacity") && integer) {
        const cli_range *range=window_range(OPT_OPACITY);
        if (number<range->low || number>range->high) return false;
        next->opacity=(unsigned)number;
        return true;
    }
#endif
    if (!strcmp(section,"touch") && !strcmp(key,"long-press-delay") &&
        numeric) {
        double ms=number;
        if (!(ms>=0 && ms<=UINT32_MAX && (uint32_t)ms==ms)) return false;
        next->long_press_delay=(uint32_t)ms;
        return true;
    }
    if (!strcmp(section,"csd") && numeric &&
        config_frame_number(next,key,number)) return true;
    if (!numeric && (!strcmp(section,"main") || !strcmp(section,"tweak") ||
        !strcmp(section,"colors") || !strcmp(section,"csd") ||
        !strcmp(section,"bell") || !strcmp(section,"mouse") || !strcmp(section,"desktop-notifications"))) {
        char name[96];
        if (snprintf(name,sizeof name,"%s.%s",section,key)<(int)sizeof name &&
            config_assign_bool(next,name,flag)) return true;
    }
    if (!strcmp(section,"main") && !strcmp(key,"resize-delay-ms") &&
        integer && number >= 0 && number <= INT32_MAX) {
        next->layout.delay_ms = (uint32_t)number;
        return true;
    }
    if (!strcmp(section,"main") && !strcmp(key,"resize-keep-grid") && !numeric) {
        next->resize_keep_grid=flag;
        return true;
    }
    if (!strcmp(section,"main") && numeric &&
        font_length(&next->face_sizes.layout,key,
                    number,false)) return true;
    if (!strcmp(section,"main") && !strcmp(key,"workers")) {
        double n=numeric ? number : -1;
        if (!(n>=0 && n<=UINT32_MAX && n==(uint32_t)n)) return false;
        next->face_sizes.workers=(uint32_t)n;
        next->face_sizes.workers_set=1;
        return true;
    }
    if (!strcmp(section,"main") && !strcmp(key,"font-size-adjustment") &&
        numeric &&
        config_font_step(next,number,NULL)) return true;
    if (!strcmp(section,"colors") && (!strcmp(key,"flash-alpha") || !strcmp(key,"alpha"))) {
        double alpha=numeric ? number : -1;
        if (alpha>=0 && alpha<=1) {
            if (!strcmp(key,"alpha")) {
                next->effect.alpha=(float)alpha;
                next->effect.specified=true;
            } else {
                next->flash.alpha=(float)alpha;
                next->flash.has_alpha=true;
            }
            return true;
        }
    }
    if (!strcmp(section,"main") && !strcmp(key,"bold-text-in-bright") && !numeric) {
        next->style.bold_bright = flag;
        return true;
    }
    if (!strcmp(section,"tweak") && (!strcmp(key,"delayed-render-lower") ||
                                     !strcmp(key,"delayed-render-upper"))) {
        double ns=numeric ? number : -1;
        if (ns>=0 && ns<=16666666 && (uint32_t)ns==ns) {
            if (!strcmp(key,"delayed-render-lower")) next->render_lower_ns=(uint32_t)ns;
            else next->render_upper_ns=(uint32_t)ns;
            return true;
        }
        app_log(APP_ERROR,"termen: %s must be an integer from 0 to 16666666 ns\n",key);
        return false;
    }
    if (!strcmp(section,"tweak") && !strcmp(key,"box-drawing-base-thickness")) {
        double n=numeric ? number : -1;
        if (!(n>=0 && n<=FLT_MAX)) return false;
        next->face_sizes.box_factor=(float)n;
        next->face_sizes.box_factor_set=1;
        return true;
    }
    if (!strcmp(section,"tweak") && (!strcmp(key,"dim-amount") || !strcmp(key,"bold-text-in-bright-amount"))) {
        double n = numeric ? number : -1;
        if (n==0 || (n>=1 && n<=FLT_MAX)) {
            if (!strcmp(key,"dim-amount")) next->style.dim_amount = (float)n;
            else next->style.bold_amount = (float)n;
            return true;
        }
    }
    if (!strcmp(section, "scrollback") && !strcmp(key, "lines")) {
        double n = numeric ? number : -1;
        if (n >= 0 && n <= UINT32_MAX && n == (uint32_t)n) {
            next->scrollback_lines = (uint32_t)n;
            return true;
        }
        app_log(APP_ERROR,"termen: scrollback.lines must be an unsigned 32-bit whole number\n");
        return false;
    }
    if (!strcmp(section, "scrollback") && !strcmp(key, "multiplier")) {
        double n = numeric ? number : -1;
        if (n >= 0 && n <= 1000) {
            next->scroll_multiplier = (float)n;
            return true;
        }
        app_log(APP_ERROR,"termen: scrollback.multiplier must be a number from 0 to 1000\n");
        return false;
    }
    if (!strcmp(section, "tweak") && !strcmp(key, "grapheme-shaping") && !numeric) {
        next->width_policy.disable_shaping = !flag;
        return true;
    }
    if (!strcmp(section, "cursor") && !strcmp(key, "blink") && !numeric) {
        next->style.blink = flag;
        return true;
    }
    if (!strcmp(section,"cursor") && (!strcmp(key,"beam-thickness") || !strcmp(key,"underline-thickness")) &&
        numeric) {
        double n = number;
        if (thickness(&next->style,key,n,true)) return true;
    }
    if (!strcmp(section, "cursor") && !strcmp(key, "blink-rate")) {
        double ms = numeric ? number : -1;
        if (ms >= 10 && ms <= INT32_MAX && ms == (uint32_t)ms) {
            next->style.blink_ms = (uint32_t)ms;
            return true;
        }
    }
    return false;
}

#ifdef _WIN32
static bool unc(const wchar_t *s)
{
    return wcsspn(s,L"\\/")>=2;
}

static bool plugin_path(const wchar_t *config,const char *name,wchar_t **pending)
{
    enum { capacity=4096 };
    wchar_t file[capacity],base[capacity],*leaf=NULL;
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name,-1,file,capacity);
    if (n<=5 || wcscmp(file+n-5,L".lua") || unc(file) || unc(config)) return false;
    DWORD len=GetFullPathNameW(config,capacity,base,&leaf);
    if (!len || len>=capacity || !leaf || unc(base)) return false;
    if (file[1]==L':') {
        if (file[2]!=L'\\' && file[2]!=L'/') return false;
        leaf=base;
    } else if (*file==L'/' || *file==L'\\') leaf=base+2;
    if ((size_t)(leaf-base)+n>capacity) return false;
    wcscpy(leaf,file);
    wchar_t *out=file;
    len=GetFullPathNameW(base,capacity,out,&leaf);
    if (!len || len>=capacity || !leaf || wcslen(leaf)<=4 || unc(out) ||
        out[1]!=L':' || wcschr(out+2,L':')) return false;
    wchar_t root[]={out[0],L':',L'\\',0};
    UINT drive=GetDriveTypeW(root);
    if (drive!=DRIVE_FIXED && drive!=DRIVE_REMOVABLE && drive!=DRIVE_RAMDISK && drive!=DRIVE_CDROM)
        return false;
    return !pending || (*pending=_wcsdup(out))!=NULL;
}
#endif

static bool import_path(startup_config *out, const char *text)
{
    return config_import_paths(out,&text,1);
}

bool config_import_paths(startup_config *out,const char *const *paths,size_t count)
{
    if (count>MAX_FILES) return false;
    if (!count) return true;
    return import_lua(out,paths,count);
}

static const char *option_string(lua_State *L, int index)
{
    size_t n;
    if (lua_type(L,index)!=LUA_TSTRING) luaL_error(L,"expected a string");
    const char *s=lua_tolstring(L,index,&n);
    if (strlen(s)!=n || !module_utf8(s,n)) luaL_error(L,"invalid UTF-8 or NUL in configuration");
    return s;
}

static void option_name(lua_State *L, int index, char *out, size_t cap, bool literal)
{
    const char *key=option_string(L,index);
    if (!*key || strlen(key)>=cap) luaL_error(L,"invalid configuration name");
    strcpy(out,key);
    if (!literal)
        for (char *p=out; *p; ++p) if (*p=='_') *p='-';
}

static bool lua_targets(lua_State *L, startup_config *cfg, const char *section, const char *key)
{
    bool mouse=!strcmp(section,"mouse-bindings");
    if (!mouse && strcmp(section,"key-bindings")) return false;
    const char *items[TERMOLE_PIPE_TARGETS];
    size_t count=lua_objlen(L,-1), seen=0;
    if (!count || count>TERMOLE_PIPE_TARGETS) return false;
    lua_pushnil(L);
    while (lua_next(L,-2)) {
        if (lua_type(L,-2)!=LUA_TNUMBER) return false;
        double index=lua_tonumber(L,-2);
        if (!(index>=1 && index<=count && (size_t)index==index)) return false;
        items[(size_t)index-1]=option_string(L,-1);
        ++seen;
        lua_pop(L,1);
    }
    return seen==count && (mouse ? config_mouse_targets(cfg,key,items,count) :
                                   config_pipe_targets(cfg,key,items,count));
}

static bool lua_option(lua_State *L, startup_config *cfg, const char *path,
                       const char *section, const char *key)
{
    if (!strcmp(section,"main") && !strcmp(key,"scrollback-lines")) {
        section="scrollback";
        key="lines";
    }
    if (!strcmp(section,"main") && !strcmp(key,"include")) {
        if (!lua_istable(L,-1)) return import_path(cfg,option_string(L,-1));
        const char *paths[MAX_FILES];
        size_t count=lua_objlen(L,-1),seen=0;
        if (count>MAX_FILES) return false;
        lua_pushnil(L);
        while (lua_next(L,-2)) {
            double i=lua_tonumber(L,-2);
            if (lua_type(L,-2)!=LUA_TNUMBER || !(i>=1 && i<=count && (size_t)i==i)) return false;
            paths[(size_t)i-1]=option_string(L,-1);
            ++seen;
            lua_pop(L,1);
        }
        return seen==count && config_import_paths(cfg,paths,count);
    }
    if (lua_istable(L,-1)) return lua_targets(L,cfg,section,key);
    if (lua_isboolean(L,-1))
        return assign_scalar(cfg,section,key,OPTION_BOOL,lua_toboolean(L,-1));
    if (lua_type(L,-1)==LUA_TNUMBER) {
        double n=lua_tonumber(L,-1);
        return assign_scalar(cfg,section,key,trunc(n)==n ? OPTION_INTEGER : OPTION_NUMBER,n);
    }
    const char *s=option_string(L,-1);
    if (!strcmp(section,"tui")) return confirmation_path(cfg,path,key,s);
    if (!strcmp(section,"main") && !strcmp(key,"initial-color-theme")) {
        if (strcmp(s,"dark") && strcmp(s,"light")) return false;
        cfg->initial_light=!strcmp(s,"light");
        return true;
    }
    return config_assign(cfg,section,key,s);
}

bool config_lua_update(lua_State *L,startup_config *cfg)
{
    if (lua_gettop(L)!=2) return false;
    char name[256];
    option_name(L,1,name,sizeof name,true);
    char *key=strchr(name,'.');
    const char *section=key ? name : "main";
    if (key) *key++=0;
    else key=name;
    if (!strcmp(section,"tui") || !strcmp(section,"main") && !strcmp(key,"script")) return false;
    if (strcmp(section,"environment") && strcmp(section,"text-bindings"))
        for (char *p=key; *p; ++p) if (*p=='_') *p='-';
    return lua_option(L,cfg,NULL,section,key);
}
#ifdef _WIN32
static void lua_selection_plugins(lua_State *L,config_source *input)
{
    luaL_checktype(L,-1,LUA_TTABLE);
    size_t count=lua_objlen(L,-1),seen=0;
    if (count>4096) luaL_error(L,"too many selection plugins");
    selection_plugins *pending=input->plugins;
    if (pending && pending->paths) luaL_error(L,"duplicate selection plugin list");
    if (pending && count) {
        pending->paths=calloc(count+1,sizeof *pending->paths);
        if (!pending->paths) luaL_error(L,"out of memory");
    }
    lua_pushnil(L);
    while (lua_next(L,-2)) {
        double i=lua_tonumber(L,-2);
        if (lua_type(L,-2)!=LUA_TNUMBER || !(i>=1 && i<=count && (size_t)i==i))
            luaL_error(L,"expected an array of selection plugins");
        ++seen;
        lua_pop(L,1);
    }
    if (seen!=count) luaL_error(L,"missing selection plugin");
    for (size_t i=0;i<count;++i) {
        lua_rawgeti(L,-1,(int)i+1);
        if (!plugin_path(input->path,option_string(L,-1),pending ? &pending->paths[i] : NULL))
            luaL_error(L,"selection plugins require local .lua paths");
        lua_pop(L,1);
    }
}
#endif

static int apply_lua_config(lua_State *L)
{
    startup_config *cfg=lua_touserdata(L,1);
    const char *path=lua_tostring(L,2);
    luaL_checktype(L,3,LUA_TTABLE);
    bool dimensions=false;
    size_t count=lua_objlen(L,3);
    for (size_t i=1;i<=count;++i) {
        lua_rawgeti(L,3,(int)i);
        lua_rawgeti(L,4,1);
        lua_rawgeti(L,4,2);
        lua_rawgeti(L,4,3);
        const char *section=option_string(L,5);
        const char *key=option_string(L,6);
        if (!*section || !*key || strlen(section)>=256 || strlen(key)>=256)
            return luaL_error(L,"invalid configuration name");
#ifdef _WIN32
        if (!strcmp(section,"selection-plugins")) {
            config_source *input=lua_touserdata(L,lua_upvalueindex(1));
            if (!input->path) return luaL_error(L,"selection plugins require a configuration file");
            lua_selection_plugins(L,input);
            lua_settop(L,3);
            continue;
        }
#endif
        if (!strcmp(section,"colors-light") || !strcmp(section,"colors-dark") || !strcmp(section,"colors")) {
            config_set_theme(cfg,!strcmp(section,"colors-light"));
            section="colors";
        }
        if (!strcmp(section,"main") && (!strcmp(key,"initial-window-size-chars") ||
                                       !strcmp(key,"initial-window-size-pixels"))) {
            if (dimensions) return luaL_error(L,"conflicting window dimensions");
            dimensions=true;
        }
        if (!lua_option(L,cfg,path,section,key))
            return luaL_error(L,"invalid configuration field %s.%s",section,key);
        lua_settop(L,3);
    }
    config_set_theme(cfg,cfg->initial_light);
    return 0;
}

typedef struct {
    const char *active[MAX_DEPTH];
    unsigned depth,files;
    size_t bytes;
} lua_load_scope;

static _Thread_local lua_load_scope *loading;

static bool evaluate_config(config_source input,startup_config *out,const char *path,
                            const char *text,size_t length)
{
    lua_load_scope root={0};
    lua_load_scope *scope=loading ? loading : &root;
    if (!text || !path || length>FILE_LIMIT || scope->depth>=MAX_DEPTH ||
        scope->files>=MAX_FILES || scope->bytes+length>8*FILE_LIMIT) {
        app_log(APP_ERROR,"termen: cannot read configuration or import limit exceeded\n");
        return false;
    }
    for (unsigned i=0;i<scope->depth;++i)
        if (!strcmp(scope->active[i],path)) {
            app_log(APP_ERROR,"termen: configuration include cycle\n");
            return false;
        }
    loading=scope;
    scope->active[scope->depth++]=path;
    ++scope->files;
    scope->bytes+=length;
    startup_config *cfg=malloc(sizeof *cfg);
    script_vm *vm=cfg ? script_vm_open() : NULL;
    bool ok=false;
    if (vm) {
        *cfg=scope->depth>1 ? *out : defaults;
        lua_State *L=script_vm_state(vm);
        script_host *host=script_lua_open(vm,path,input.checking);
        if (host) {
            script_lua_candidate(host,cfg);
            lua_pushlightuserdata(L,&input);
            lua_pushcclosure(L,apply_lua_config,1);
            lua_pushlightuserdata(L,cfg);
            lua_pushstring(L,path);
            const char *label=lua_pushfstring(L,"@%s",path);
            if (!script_vm_eval(vm,label,text,length,1,1000)) {
                lua_remove(L,-2);
                ok=!script_lua_prepare(host) && !script_vm_call(vm,3,0,1000);
            }
        }
        if (ok) *out=*cfg;
        else app_log(APP_ERROR,"termen: Lua: %s\n",script_vm_error(L,"cannot create Lua host"));
        if (host) {
            script_lua_candidate(host,NULL);
            if (ok && input.lua_host) *input.lua_host=host;
            else script_close(host);
            vm=NULL;
        }
    } else app_log(APP_ERROR,"termen: cannot read Lua configuration\n");
    script_vm_close(vm);
    free(cfg);
    --scope->depth;
    if (scope==&root) loading=NULL;
    return ok;
}

static bool read_lua_config(config_source input,startup_config *out)
{
    char *path=script_path(input.path);
    size_t length=0;
    char *text=path ? script_source(path,&length) : NULL;
    bool ok=evaluate_config(input,out,path,text,length);
    free(text);
    free(path);
    return ok;
}

static bool import_lua(startup_config *out,const char *const *paths,size_t count)
{
    startup_config *next=malloc(sizeof *next);
    if (!next) return false;
    *next=*out;
    lua_load_scope root={.depth=1,.active={"<override>"}};
    if (!loading) loading=&root;
    bool ok=true;
    for (size_t i=0;ok && i<count;++i) {
        size_t n=strlen(paths[i]);
        if (n<5 || strcmp(paths[i]+n-4,".lua")) { ok=false; break; }
        config_char *path=include_file_name(paths[i]);
        ok=path && read_lua_config((config_source){.path=path,.checking=true},next);
        free(path);
    }
    if (loading==&root) loading=NULL;
    if (ok) *out=*next;
    free(next);
    return ok;
}

bool config_lua_text(const char *text,startup_config *out)
{
    if (!text) return false;
    if (!*text) { *out=defaults; return true; }
    startup_config *candidate=malloc(sizeof *candidate);
    bool ok=candidate && evaluate_config((config_source){.checking=true},candidate,"settings",text,strlen(text))
            && config_valid_settings(candidate);
    if (ok) *out=*candidate;
    free(candidate);
    return ok;
}

static int read_path(config_source input, bool optional, startup_config *out,bool reloading)
{
    const config_char *path=input.path;
#ifdef _WIN32
    FILE *file = _wfopen(path, L"rb");
#else
    FILE *file = fopen(path, "rb");
#endif
    if (!file) {
        if (optional && errno == ENOENT) return 0;
        perror("termen: configuration");
        return -1;
    }
    size_t n=path_len(path);
    fclose(file);
    (void)reloading;
    if (n>=5 && !memcmp(path+n-5,PATH_TEXT(".toml"),5*sizeof *path)) {
        app_log(APP_ERROR,"termen: TOML configuration was removed. Use init.lua.\n");
        return -1;
    }
    if (n>=3 && !memcmp(path+n-3,PATH_TEXT(".js"),3*sizeof *path)) {
        app_log(APP_ERROR,"termen: JavaScript was removed. Use init.lua.\n");
        return -1;
    }
    bool ok=read_lua_config(input,out);
    if (ok) out->file_loaded = true;
    return ok ? 1 : -1;
}

static int read_default(config_source input,const config_char *base, const config_char *suffix, startup_config *out,bool reloading)
{
    if (!config_path_absolute(base)) return 0;
    size_t n = path_len(base), m = path_len(suffix) + 1;
    config_char *path = malloc((n + m) * sizeof(*path));
    if (!path) return -1;
    memcpy(path, base, n * sizeof(*path));
    memcpy(path + n, suffix, m * sizeof(*path));
    input.path=path;
    int result = read_path(input, true, out,reloading);
    free(path);
    return result;
}

static const config_char *config_root(bool *home)
{
    const config_char *root = path_env(PATH_TEXT("XDG_CONFIG_HOME"));
    *home=!config_path_absolute(root);
    if (*home) {
        root = path_env(PATH_TEXT("HOME"));
        if (!config_path_absolute(root)) root = path_env(PATH_TEXT("USERPROFILE"));
    }
    return root;
}

bool config_find_app(const config_char *name,config_char *path,size_t capacity)
{
    if (!name || !*name) return false;
    for (const config_char *p=name; *p; ++p)
        if ((unsigned)*p<128 && !((*p>='a' && *p<='z') || (*p>='A' && *p<='Z') ||
            (*p>='0' && *p<='9') || *p=='-' || *p=='_')) return false;
    bool home;
    const config_char *root=config_root(&home);
    const config_char *dir=home ? PATH_TEXT("/.config/termen/apps/") : PATH_TEXT("/termen/apps/");
    const config_char *suffixes[]={PATH_TEXT(".lua"),PATH_TEXT("/init.lua")};
    for (int location=0;location<2;++location) {
        if (location) {
#ifdef _WIN32
            root=_wgetenv(L"APPDATA");
            dir=L"/Termen/apps/";
#else
            break;
#endif
        }
        if (!config_path_absolute(root)) continue;
        for (unsigned i=0;i<2;++i) {
            const config_char *parts[]={root,dir,name,suffixes[i]};
            size_t used=0;
            for (unsigned j=0;j<4;++j) {
                size_t n=path_len(parts[j]);
                if (n>=capacity-used) return false;
                memcpy(path+used,parts[j],(n+1)*sizeof *path);
                used+=n;
            }
#ifdef _WIN32
            FILE *file=_wfopen(path,L"rb");
#else
            FILE *file=fopen(path,"rb");
#endif
            if (file) { fclose(file); return true; }
            if (errno!=ENOENT && errno!=ENOTDIR) return false;
        }
    }
    return false;
}

static bool load_settings(config_source input, startup_config *out,bool reloading)
{
    if (input.path) return read_path(input, false, out,reloading) == 1;
    bool home;
    const config_char *root=config_root(&home);
    int result=read_default(input,root,
        home ? PATH_TEXT("/.config/termen/init.lua") : PATH_TEXT("/termen/init.lua"),out,reloading);
#ifdef _WIN32
    if (!result) result = read_default(input,_wgetenv(L"APPDATA"), L"/Termen/init.lua", out,reloading);
#endif
    if (!result) *out = defaults;
    return result >= 0;
}

bool config_load(const config_char *path, startup_config *out)
{
    return load_settings((config_source){.path=path},out,false);
}

static _Thread_local const config_char *client_base;

void config_client_directory(const config_char *base)
{
    client_base=base;
}

bool config_resolve_directory(startup_config *cfg)
{
    if (!cfg->has_directory) return true;
    if (!cfg->directory[0]) goto invalid;
    const config_char *path=cfg->directory;
    config_char joined[4096];
    if (client_base && path[0]!='/'
#ifdef _WIN32
        && path[0]!='\\' && path[1]!=':'
#endif
    ) {
        size_t base=path_len(client_base),len=path_len(path);
        if (base+len+2>sizeof joined/sizeof *joined) goto invalid;
        memcpy(joined,client_base,base*sizeof *joined);
        joined[base]='/';
        memcpy(joined+base+1,path,(len+1)*sizeof *joined);
        path=joined;
    }
#ifdef _WIN32
    wchar_t absolute[ARRAYSIZE(cfg->directory)];
    DWORD n=GetFullPathNameW(path,ARRAYSIZE(absolute),absolute,NULL);
    if (!n || n>=ARRAYSIZE(absolute)) goto invalid;
    DWORD attributes=GetFileAttributesW(absolute);
    if (attributes==INVALID_FILE_ATTRIBUTES || !(attributes&FILE_ATTRIBUTE_DIRECTORY)) goto invalid;
    wcscpy(cfg->directory,absolute);
#else
    char *absolute=realpath(path,NULL);
    if (!absolute) goto invalid;
    struct stat st;
    bool valid=strlen(absolute)<sizeof cfg->directory && !stat(absolute,&st) &&
               S_ISDIR(st.st_mode) && !access(absolute,X_OK);
    if (valid) strcpy(cfg->directory,absolute);
    free(absolute);
    if (!valid) goto invalid;
#endif
    cfg->directory_pending=false;
    return true;
invalid:
    app_log(APP_ERROR,"termen: invalid working directory\n");
    return false;
}

/* Decode only a list of quoted strings. Never evaluate command-line values. */
static bool override_list(char *text, const char **items, size_t capacity, size_t *count)
{
    const char *space=" \t\r\n";
    char *p=text+strspn(text,space);
    if (*p++!='[') return false;
    *count=0;
    for (;;) {
        p+=strspn(p,space);
        if (*p==']') return !p[1+strspn(p+1,space)];
        if (*count==capacity || (*p!='"' && *p!='\'')) return false;
        char quote=*p++;
        bool triple=p[0]==quote && p[1]==quote;
        if (triple) p+=2;
        char *out=p;
        items[(*count)++]=out;
        while (*p!=quote || (triple && (p[1]!=quote || p[2]!=quote))) {
            if ((unsigned char)*p<32) return false;
            if (quote=='"' && *p=='\\') {
                ++p;
                if (!*p) return false;
                const char *escapes="\"\\btnfr";
                const char *at=strchr(escapes,*p++);
                if (!at) return false;
                *out++="\"\\\b\t\n\f\r"[at-escapes];
            } else *out++=*p++;
        }
        p+=triple ? 3 : 1;
        *out=0;
        p+=strspn(p,space);
        if (*p==',') ++p;
        else if (*p!=']') return false;
    }
}

static bool apply_override(startup_config *cfg,char *item)
{
    char *value=strchr(item,'=');
    if (!value) return false;
    *value++=0;
    char *dot=strchr(item,'.');
    if (dot) *dot=0;
    const char *section=dot ? item : "main";
    const char *key=dot ? dot+1 : item;
    if (!*section || !*key) return false;
    if (strcmp(section,"environment") && strcmp(section,"text-bindings") && strncmp(section,"regex:",6)) {
        for (char *p=dot ? dot+1 : item; *p; ++p) if (*p=='_') *p='-';
    }
    if (!strcmp(section,"main") && !strcmp(key,"scrollback-lines")) {
        section="scrollback";
        key="lines";
    }
    if (!strcmp(section,"main") && !strcmp(key,"initial-color-theme")) {
        if (strcmp(value,"dark") && strcmp(value,"light")) return false;
        cfg->initial_light=!strcmp(value,"light");
        config_set_theme(cfg,cfg->initial_light);
        return true;
    }
    bool include=!strcmp(section,"main") && !strcmp(key,"include");
    const char *list=value+strspn(value," \t\r\n");
    size_t length=strlen(list);
    while (length && strchr(" \t\r\n",list[length-1])) --length;
    bool array=length>=2 && *list=='[' && list[length-1]==']';
    if (include && !array) return import_path(cfg,value);
    if (array && (include || !strcmp(section,"key-bindings") || !strcmp(section,"mouse-bindings"))) {
        const char *items[TERMOLE_PIPE_TARGETS];
        size_t count;
        if (!override_list(value,items,TERMOLE_PIPE_TARGETS,&count)) return false;
        if (include) return count<=MAX_FILES && config_import_paths(cfg,items,count);
        return !strcmp(section,"mouse-bindings") ? config_mouse_targets(cfg,key,items,count) :
                                                 config_pipe_targets(cfg,key,items,count);
    }
    bool light=cfg->light;
    if (!strcmp(section,"colors-dark") || !strcmp(section,"colors-light")) {
        config_set_theme(cfg,!strcmp(section,"colors-light"));
        section="colors";
    } else if (!strcmp(section,"colors")) config_set_theme(cfg,false);
    // Numeric titles, hex colors and environment values are literal strings.
    bool ok=config_assign(cfg,section,key,value);
    if (!ok) {
        char literal[128];
        static const char names[]="abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_";
        if (strlen(value)>=sizeof literal || strspn(section,names)!=strlen(section) ||
            strspn(key,names)!=strlen(key)) return false;
        for (size_t i=0;i<=strlen(value);++i)
            literal[i]=value[i]>='A' && value[i]<='Z' ? value[i]+32 : value[i];
        if (!strcmp(literal,"yes")) strcpy(literal,"true");
        if (!strcmp(literal,"no")) strcpy(literal,"false");
        if (strcmp(literal,"true") && strcmp(literal,"false") &&
            strspn(literal,"0123456789.+-e")!=strlen(literal)) return false;
        if (!strcmp(literal,"true") || !strcmp(literal,"false")) {
            ok=assign_scalar(cfg,section,key,OPTION_BOOL,!strcmp(literal,"true"));
        } else {
            char *end;
            errno=0;
            double number=strtod(literal,&end);
            enum scalar_kind kind=strpbrk(literal,".e") ? OPTION_NUMBER : OPTION_INTEGER;
            ok=end!=literal && !*end && !errno && assign_scalar(cfg,section,key,kind,number);
        }
    }
    config_set_theme(cfg,light);
    return ok;
}

bool config_window_identity(startup_config *cfg,const config_char *title,const config_char *app_id)
{
    if (app_id) {
#ifdef _WIN32
        char id[sizeof cfg->app_id];
        if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, app_id, -1, id, sizeof id, NULL, NULL)) return false;
#else
        const char *id=app_id;
#endif
        if (!config_assign(cfg,"main","app-id",id)) return false;
    }
    if (title) {
#ifdef _WIN32
        if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, title, -1, cfg->title,
                                 sizeof(cfg->title), NULL, NULL)) return false;
        cfg->has_title = true;
#else
        if (!config_assign(cfg, "main", "title", title)) return false;
#endif
    }
    cfg->cli_title=title;
    cfg->cli_app_id=app_id;
    return true;
}

static bool override_item(startup_config *cfg,const config_char *arg)
{
#ifdef _WIN32
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,arg,-1,NULL,0,NULL,NULL);
    char *item=n>0 ? malloc(n) : NULL;
    bool ok=item && WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,arg,-1,item,n,NULL,NULL);
#else
    char *item=strdup(arg);
    bool ok=item!=NULL;
#endif
    ok=ok && apply_override(cfg,item);
    free(item);
    return ok;
}

bool config_begin(config_source source,const startup_config *previous,startup_config *candidate)
{
    if (source.no_config) {
        *candidate=defaults;
        candidate->no_config=true;
    } else if (!load_settings(source,candidate,previous!=NULL)) return false;
    if (previous && previous->file_loaded && !candidate->file_loaded) {
        app_log(APP_ERROR,"termen: configuration disappeared, keeping previous settings\n");
        return false;
    }
    // A hosted session inherits its caller's directory even without a script.
    // Seed it before script evaluation so immediate launches use the same base.
    if (client_base && !candidate->has_directory) {
        size_t len=path_len(client_base);
        if (len>=sizeof candidate->directory/sizeof *candidate->directory) return false;
        memcpy(candidate->directory,client_base,(len+1)*sizeof *client_base);
        candidate->has_directory=true;
    }
    return true;
}

bool config_finish(startup_config *candidate,const startup_config *previous,const config_char *directory,
                   const config_char *const *items,size_t count)
{
    candidate->overrides=count ? items : NULL;
    candidate->override_count=count;
    for (size_t i=0;i<count;++i) {
        if (!override_item(candidate,items[i])) {
            app_log(APP_ERROR,"termen: invalid override #%zu\n",i+1);
            return false;
        }
    }
    if (directory) {
        size_t len=0;
        while (len<sizeof candidate->directory/sizeof *candidate->directory && directory[len]) ++len;
        if (len>=sizeof candidate->directory/sizeof *candidate->directory) {
            return false;
        }
        memcpy(candidate->directory,directory,(len+1)*sizeof *directory);
        candidate->has_directory=true;
    }
    if ((previous && !config_window_identity(candidate,previous->cli_title,previous->cli_app_id)) ||
        !config_resolve_directory(candidate) || !config_valid_settings(candidate)) {
        return false;
    }
    if (previous) candidate->zoom=previous->zoom;
    if (previous && previous->initial_light == candidate->initial_light)
        config_set_theme(candidate, previous->light);
    return true;
}
