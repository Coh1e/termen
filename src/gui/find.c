#include "gui/find.h"
#include "core/unicode.h"
#include <string.h>

int find_binding(const termole_shortcuts *keys,unsigned key,unsigned mods)
{
    int op=termole_mode_lookup(keys,0,key,mods);
    if (op) return op;
    if (key>=TERMOLE_KEYPAD_BASE && key<TERMOLE_COMMAND_BASE) {
        op=termole_mode_lookup(keys,0,key-TERMOLE_KEYPAD_BASE,mods);
        if (op) return op;
    }
    unsigned action=termole_shortcut(keys,key,mods);
    if (action==ACTION_SEARCH_START) return FIND_BEGIN;
    if (action==TERMOLE_SHORTCUT_PASTE) op=MODE_CLIPBOARD_PASTE;
    else if (action==TERMOLE_SHORTCUT_PRIMARY) op=MODE_PRIMARY_PASTE;
    else if (action==ACTION_UNICODE_INPUT) op=MODE_UNICODE_INPUT;
    else for (int i=0;i<8;++i)
        if (action==((unsigned)ACTION_SCROLL_UP_PAGE<<i)) op=MODE_SCROLLBACK_UP_PAGE+i;
    return (keys->modes.replaced & (UINT64_C(1)<<op)) ? 0 : op;
}

static bool whitespace(uint32_t c)
{
    return c==32 || (c>=9 && c<=13) || c==0x85 || c==0xa0 || c==0x1680 ||
        (c>=0x2000 && c<=0x200a) || c==0x2028 || c==0x2029 || c==0x202f ||
        c==0x205f || c==0x3000;
}

size_t find_cluster_text(const char **text,size_t *remaining,termole_cell *cell,uint32_t *points)
{
    size_t count=0;
    termole_grapheme state={0};
    termole_utf8_decoder decoder={0};
    const char *next=*text;
    size_t n=*remaining;
    uint32_t cp;
    *cell=(termole_cell){0};
    while (termole_utf8_next(&decoder,&next,&n,&cp)) {
        if (termole_grapheme_break(&state,cp) && cell->codepoint_count) break;
        *text=next;
        *remaining=n;

        if (points && count<FIND_CAP) points[count]=cp;
        ++count;
        if (cell->codepoint_count<TERMOLE_CELL_MAX_CODEPOINTS)
            cell->codepoints[cell->codepoint_count++]=cp;
        int width=cp=='\n' ? 1 : termole_codepoint_width(cp);
        if (cp==0xfe0f && termole_emoji_base(cell->codepoints[0])) width=2;
        if (width>cell->width) cell->width=(uint8_t)width;
    }
    return count>FIND_CAP ? FIND_CAP : count;
}

bool find_cluster(const char **text,size_t *remaining,termole_cell *cell)
{
    return find_cluster_text(text,remaining,cell,NULL)!=0;
}

/* Inserting or deleting text can join clusters on either side of the edit. */
static size_t boundaries(termole_find *f,uint16_t *starts,bool *spaces)
{
    const char *p=f->query;
    size_t n=f->length,count=0;
    termole_cell cell;
    while (n) {
        size_t pos=f->length-n;
        if (!find_cluster(&p,&n,&cell)) break;
        starts[count]=(uint16_t)pos;
        spaces[count++]=whitespace(cell.codepoints[0]);
    }
    starts[count]=(uint16_t)f->length;
    size_t i=0;
    while (starts[i]<f->cursor) ++i;
    f->cursor=starts[i];
    return i;
}

static bool edit(termole_find *f,int op,const char *input,size_t n)
{
    uint16_t starts[FIND_CAP+1];
    bool spaces[FIND_CAP];
    if (op==FIND_INSERT) {
        char buf[FIND_CAP];
        size_t size=0;
        for (size_t i=0;i<n;++i) {
            unsigned char c=input[i];
            if (c=='\r' && i+1<n && input[i+1]=='\n') continue;
            if (size>=FIND_CAP-f->length) return false;
            buf[size++]=c<32 || c==127 ? ' ' : (char)c;
        }
        termole_utf8_decoder dec={0};
        const char *p=buf;
        size_t left=size;
        uint32_t cp;
        while (termole_utf8_next(&dec,&p,&left,&cp)) if (dec.malformed) return false;
        if (dec.remaining || !size) return false;
        memmove(f->query+f->cursor+size,f->query+f->cursor,f->length-f->cursor);
        memcpy(f->query+f->cursor,buf,size);
        f->length+=size;
        f->cursor+=size;
    } else {
        size_t i=boundaries(f,starts,spaces),to;
        switch (op) {
        case MODE_CURSOR_LEFT: case MODE_DELETE_PREV: to=starts[i ? i-1 : 0]; break;
        case MODE_CURSOR_RIGHT: case MODE_DELETE_NEXT: to=starts[i+(f->cursor<f->length)]; break;
        case MODE_CURSOR_HOME: case MODE_DELETE_TO_START: to=0; break;
        case MODE_CURSOR_END: case MODE_DELETE_TO_END: to=f->length; break;
        case MODE_CURSOR_LEFT_WORD: case MODE_DELETE_PREV_WORD:
            while (i && spaces[i-1]) --i;
            while (i && !spaces[i-1]) --i;
            to=starts[i]; break;
        case MODE_CURSOR_RIGHT_WORD: case MODE_DELETE_NEXT_WORD:
            while (starts[i]<f->length && !spaces[i]) ++i;
            while (starts[i]<f->length && spaces[i]) ++i;
            to=starts[i]; break;
        default: return false;
        }
        if (op<MODE_DELETE_PREV) { f->cursor=to; return false; }
        if (to==f->cursor) return false;
        size_t a=to<f->cursor ? to : f->cursor,b=to>f->cursor ? to : f->cursor;
        memmove(f->query+a,f->query+b,f->length-b);
        f->length-=b-a;
        f->cursor=a;
    }
    boundaries(f,starts,spaces);
    return true;
}

bool find_apply(termole_vt *vt,termole_find *f,int op,const char *input,size_t n,int offset)
{
    if (!vt || !f || (!input && n) || (!f->active && op!=FIND_BEGIN)) return false;
    termole_document_state doc;
    if (termole_vt_document_state(vt,&doc)) return false;
    if (op==FIND_BEGIN && f->active) {
        if (!f->length) return false;
        op=MODE_FIND_PREV;
    }
    if (op==FIND_BEGIN) {
        f->active=true;
        f->length=f->cursor=0;
        if (offset>=0) {
            termole_vt_scroll(vt,INT32_MAX);
            termole_vt_scroll(vt,-offset);
        }
    } else if (doc.output_serial!=f->revision || doc.generation!=f->generation) {
        if (op!=MODE_CANCEL && termole_vt_search(vt,TERMOLE_SEARCH_REFRESH,NULL,0,-1,&f->hit))
            return false;
    } else if (op==FIND_REFRESH) return false;
    f->revision=doc.output_serial;
    f->generation=doc.generation;
    if (op==FIND_REFRESH) return true;
    termole_search_action action=TERMOLE_SEARCH_UPDATE;
    if (op==MODE_CANCEL || op==MODE_COMMIT) {
        action=op==MODE_CANCEL ? TERMOLE_SEARCH_CANCEL : TERMOLE_SEARCH_ACCEPT;
        if (f->length) {
            memcpy(f->previous,f->query,f->length);
            f->saved=f->length;
        }
        f->active=false;
    } else if (op==MODE_FIND_PREV || op==MODE_FIND_NEXT) {
        if (!f->length && f->saved) {
            memcpy(f->query,f->previous,f->saved);
            f->cursor=f->length=f->saved;
        } else action=op==MODE_FIND_PREV ? TERMOLE_SEARCH_OLDER : TERMOLE_SEARCH_NEWER;
    } else if (op>=MODE_EXTEND_CHAR && op<=MODE_EXTEND_LINE_DOWN) {
        int index=op-MODE_EXTEND_CHAR;
        int dir=index>=6 ? (index==6 ? -1 : 1) : (index%2 ? -1 : 1);
        char expanded[FIND_CAP];
        size_t size=0;
        if (termole_vt_search_extend(vt,dir,(termole_search_extent)(index/2),
                                     expanded,FIND_CAP,&size,&f->hit)) return false;
        if (size) {
            if (dir<0 && size>=f->length && !memcmp(expanded+size-f->length,f->query,f->length)) {
                if (f->cursor) f->cursor+=size-f->length;
            } else if (f->cursor==f->length || size<f->length || memcmp(expanded,f->query,f->length))
                f->cursor=size;
            memcpy(f->query,expanded,size);
            f->length=size;
            uint16_t starts[FIND_CAP+1];
            bool spaces[FIND_CAP];
            boundaries(f,starts,spaces);
        }
        return true;
    } else if (op>=MODE_SCROLLBACK_UP_PAGE && op<=MODE_SCROLLBACK_END) {
        int delta=termole_scroll_delta((unsigned)ACTION_SCROLL_UP_PAGE<<(op-MODE_SCROLLBACK_UP_PAGE),doc.rows);
        int64_t next=(int64_t)f->hit.scroll_offset-delta;
        f->hit.scroll_offset=next<0 ? 0 : next>doc.history ? doc.history : (uint32_t)next;
        return !termole_vt_scroll(vt,delta);
    } else if (op!=FIND_BEGIN && !edit(f,op,input,n)) return true;
    if (termole_vt_search(vt,action,f->query,f->length,-1,&f->hit)) return false;
    if (action==TERMOLE_SEARCH_UPDATE && op==MODE_FIND_NEXT && f->hit.total)
        return !termole_vt_search(vt,TERMOLE_SEARCH_NEWER,NULL,0,-1,&f->hit);
    return true;
}
