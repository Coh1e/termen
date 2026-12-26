#pragma once
#include "core/links.h"
#include "core/frame_text.h"
#include "gui/keyboard.h"
#include <termole/shortcuts.h>
#include <string.h>

typedef struct {
    termole_links *snapshot;
    unsigned action;
    bool detail, ready;
    const char *target;
} link_mode;

enum link_result { LINK_WAIT, LINK_CANCEL, LINK_COPY, LINK_INSERT, LINK_OPEN };

static inline void link_close(link_mode *mode)
{
    termole_links_free(mode->snapshot);
    *mode=(link_mode){0};
}

/* Takes ownership of the captured viewport, including on a miss. */
static inline const char *link_pick(link_mode *mode,termole_links *snapshot,int x,int y,
                                    int width,int height,bool copy)
{
    const char *target=x>=0 && y>=0 && width>0 && height>0 ?
        termole_links_hit(snapshot,x/width,y/height) : NULL;
    if (!target) {
        termole_links_free(snapshot);
        return NULL;
    }
    *mode=(link_mode){.snapshot=snapshot,.action=copy ? ACTION_URL_COPY : ACTION_URL_LAUNCH,
                      .target=target};
    return target;
}

static inline bool link_action(unsigned action)
{
    return action==ACTION_URL_COPY || action==ACTION_URL_LAUNCH || action==ACTION_URL_PERSISTENT;
}

static inline enum link_result link_press(link_mode *mode,const termole_shortcuts *keys,unsigned key,unsigned mods,
                                          uint32_t scalar,bool altgr,bool insert)
{
    int op=termole_mode_lookup(keys,1,key,mods);
    if (op==MODE_URL_CANCEL || (mode->target && key==27)) return LINK_CANCEL;
    if (mode->target) return key==13 && !mods && mode->ready ? LINK_OPEN : LINK_WAIT;
    if (op==MODE_URL_TOGGLE_URL_VISIBLE) {
        mode->detail=!mode->detail;
        return LINK_WAIT;
    }
    if ((mods & KM_SUPER) || (!altgr && (mods & (KM_CTRL|KM_ALT)))) return LINK_WAIT;
    if (key==8) scalar=8;
    else if (key>=96 && key<=105) scalar='0'+key-96;
    else if (!scalar && ((key>='A' && key<='Z') || (key>='0' && key<='9'))) scalar=key;
    mode->target=termole_links_input(mode->snapshot,scalar);
    if (!mode->target || mode->action!=ACTION_URL_COPY) return LINK_WAIT;
    return insert && (mods&KM_SHIFT) ? LINK_INSERT : LINK_COPY;
}

static inline void link_finish(link_mode *mode,enum link_result result)
{
    if (result==LINK_OPEN && mode->action==ACTION_URL_PERSISTENT) {
        mode->target=NULL;
        mode->ready=false;
        termole_links_reset(mode->snapshot);
    } else if (result!=LINK_WAIT) link_close(mode);
}

static inline bool link_draw(link_mode *mode,const termole_style *style,termole_frame *frame)
{
    mode->ready=false;
    if (!termole_links_frame(mode->snapshot,style,frame,mode->detail)) return false;
    frame->scroll_offset=0;
    if (!mode->target) return true;
    /* Display every byte before enabling launch. Escape non-ASCII and invisible
       bytes so bidi controls cannot rearrange the question or target. */
    const char *prompt="Open? Enter/Esc ";
    size_t capacity=(size_t)frame->columns*frame->rows, length=strlen(prompt);
    const unsigned char *uri=(const unsigned char *)mode->target;
    for (size_t i=0;uri[i];++i) length+=uri[i]>=127 ? 4 : 1;
    if (length>capacity) {
        prompt="URL too long. Esc";
        uri=(const unsigned char *)"";
        length=strlen(prompt);
    } else mode->ready=true;
    size_t start=length>=capacity ? 0 : (capacity-length)/frame->columns*frame->columns;
    termole_cell cell={.width=1,.codepoint_count=1,
        .foreground=style->has_jump_colors ? style->jump_fg : frame_overlay_color(frame,style,0),
        .background=style->has_jump_colors ? style->jump_bg : frame_overlay_color(frame,style,3)};
    static const char hex[]="0123456789ABCDEF";
    unsigned part=0;
    for (size_t i=start;i<capacity;++i) {
        unsigned c=' ';
        if (*prompt) c=(unsigned char)*prompt++;
        else if (*uri>=127) {
            c=part==0 ? '\\' : part==1 ? 'x' : part==2 ? hex[*uri>>4] : hex[*uri&15];
            if (++part==4) { ++uri; part=0; }
        } else if (*uri) c=*uri++;
        cell.codepoints[0]=c;
        frame->cells[i]=cell;
    }
    return true;
}
