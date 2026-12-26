#include "gui/paste.h"
#include "core/unicode.h"
#include "core/frame_text.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

enum paste_result paste_encode(const char *text, size_t size, bool bracketed, bool confirmed,
                               char *out, size_t capacity, size_t *written)
{
    *written = 0;
    if (!size) return PASTE_READY;
    if (!text || !out) return PASTE_ERROR;
    if (!confirmed && (memchr(text, '\r', size) || memchr(text, '\n', size))) return PASTE_CONFIRM;
    size_t n = bracketed ? 6 : 0;
    termole_utf8_decoder decoder = {0};
    while (size) {
        const char *start = text;
        uint32_t cp;
        if (!termole_utf8_next(&decoder, &text, &size, &cp)) return PASTE_ERROR;
        size_t bytes = (size_t)(text - start);
        if (cp == 0xfffd && (bytes != 3 || memcmp(start, "\xef\xbf\xbd", 3))) return PASTE_ERROR;
        if (cp == '\r' || cp == '\n') {
            if (cp == '\r' && size && *text == '\n') { ++text; --size; }
            if (n >= capacity) return PASTE_ERROR;
            out[n++] = bracketed ? '\n' : '\r';
        } else if ((cp < 32 && cp != '\t') || (cp >= 127 && cp <= 159)) {
            if (!confirmed && !bracketed) return PASTE_CONFIRM;
        } else {
            if (n > capacity || bytes > capacity - n) return PASTE_ERROR;
            memcpy(out + n, start, bytes);
            n += bytes;
        }
    }
    if (bracketed) {
        if (n == 6) return PASTE_READY;
        if (capacity - n < 6) return PASTE_ERROR;
        memcpy(out, "\033[200~", 6);
        memcpy(out + n, "\033[201~", 6);
        n += 6;
    }
    *written = n;
    return PASTE_READY;
}

void paste_clear(paste_prompt *p)
{
    free(p->text);
    *p = (paste_prompt){0};
}

static void cell(termole_cell *c, uint32_t cp, int width, bool selected)
{
    *c = (termole_cell){.codepoints = {cp}, .codepoint_count = 1, .width = width,
        .continuation = !width, .foreground_is_default = 1, .background_is_default = 1,
        .attributes = selected ? TERMOLE_CELL_INVERSE : 0};
}

static void label(termole_cell *row, int width, const char *s, bool selected)
{
    for (int i = 0; i < width && s[i]; ++i) cell(row + i, s[i], 1, selected);
}

uint32_t paste_preview_character(uint32_t cp)
{
    if (cp<32) return 0x2400+cp;
    if (cp==127) return 0x2421;
    if ((cp>=128 && cp<=159) || cp==0x61c || cp==0x200e || cp==0x200f ||
        (cp>=0x2028 && cp<=0x202e) || (cp>=0x2066 && cp<=0x2069)) return 0xfffd;
    return cp;
}

/* Measure and draw with the same byte boundaries. Never change the payload. */
static size_t preview_line(const paste_prompt *p,size_t start,int span,termole_cell *line,int *used)
{
    const char *s=p->text+start;
    size_t left=p->size-start;
    termole_utf8_decoder decoder={0};
    int col=0;
    termole_cell *base=NULL;
    while (left) {
        size_t before=left;
        uint32_t cp;
        if (!termole_utf8_next(&decoder,&s,&left,&cp)) { left=0; break; }
        if (cp=='\r' || cp=='\n') {
            if (cp=='\r' && left && *s=='\n') --left;
            break;
        }
        cp=paste_preview_character(cp);
        int width=termole_codepoint_width(cp);
        if (width<=0) {
            if (base && base->codepoint_count<TERMOLE_CELL_MAX_CODEPOINTS)
                base->codepoints[base->codepoint_count++]=cp;
            continue;
        }
        if (col+width>span) { left=before; break; }
        if (line) {
            base=line+col;
            cell(base,cp,width,false);
            if (width==2) cell(base+1,0,0,false);
        }
        col+=width;
    }
    *used=col;
    return p->size-left;
}

static void paint_strip(termole_cell *cells,int n,uint32_t fg,uint32_t bg)
{
    for (int i=0;i<n;i++) {
        cells[i].foreground_is_default=cells[i].background_is_default=0;
        cells[i].foreground=fg;
        cells[i].background=bg;
        cells[i].attributes=0;
    }
}

void paste_draw(paste_prompt *p, termole_frame *f,const termole_style *style)
{
    if (!p->text) return;
    f->cursor_visible=0;
    int cols=f->columns,rows=f->rows;
    const char *title=!p->osc52_target ? "Paste text?" :
        p->osc52_target=='c' ? "Share clipboard?" : "Share primary?";
    int limit=cols>=40 ? cols-4 : cols;
    if (limit>76) limit=76;
    int inset=limit<24 ? 1 : 2;
    int span=limit-2*inset;
    const char *question=p->osc52_target=='c' ? "Share clipboard with this program?" :
                                                  "Share primary with this program?";
    bool bar=p->osc52_target && cols>=(int)strlen(question)+18;
    if (bar) title=question;
    else if (!p->osc52_target && span>=17) title="Paste this input?";
    int length=(int)strlen(title);
    int headers=span>0 ? (length+span-1)/span : 0;
    if (!rows || cols<7 || (!bar && rows<headers+2)) {
        p->pressed=p->button=p->lines=p->width=0;
        p->accept=false;
        if (cols && rows) label(f->cells,cols,"Esc: cancel",true);
        return;
    }
    int visible=rows-headers-1;
    if (visible>12) visible=12;
    size_t at=p->page;
    int count=0,widest=length>17 ? length : 17;
    if (bar) visible=0;
    while (count<visible && at<p->size) {
        int width;
        at=preview_line(p,at,span,NULL,&width);
        if (width>widest) widest=width;
        ++count;
    }
    p->next=at;
    int w=widest+2*inset;
    if (w>limit) w=limit;
    int h=headers+count+1;
    int padding=rows>=h+4;
    h+=4*padding;
    if (bar) { w=cols; h=1; padding=0; inset=1; headers=1; }
    int x=(cols-w)/2,y=bar ? rows-1 : (rows-h)/2;
    int button=w>=15 ? 7 : (w-1)/2;
    int left=bar ? cols-16 : x+(w-2*button-1)/2,row=y+h-1-padding;
    if (p->left!=left || p->row!=row || p->button!=button) p->pressed=0;
    p->left=left;
    p->row=row;
    p->button=button;
    p->span=span;
    p->visible=visible;
    p->width=w;
    p->lines=count;
    termole_cell *top=f->cells+y*cols+x;
    for (int r=0;r<h;r++) {
        termole_cell *line=top+r*cols;
        if (x && line->continuation) cell(line-1,' ',1,false);
        if (x+w<cols && line[w].continuation) cell(line+w,' ',1,false);
        for (int i=0;i<w;i++) cell(line+i,' ',1,r>=padding && r<padding+headers);
    }
    for (int i=0;i<headers;i++)
        label(top+(padding+i)*cols+inset,w-2*inset,title+i*span,true);
    at=p->page;
    for (int r=0;r<count;r++) {
        int width;
        at=preview_line(p,at,span,top+(2*padding+headers+r)*cols+inset,&width);
    }
    termole_cell *buttons=f->cells+row*cols+left;
    label(buttons,button,button>=6 ? "Cancel" : "No",!p->accept);
    label(buttons+button+1,button,button<5 ? "Yes" : p->osc52_target ? "Allow" : "Paste",p->accept);
    if (!bar && p->next<p->size) cell(top+(2*padding+headers+count-1)*cols+w-1,0x2193,1,false);
    uint32_t fg=style->has_indicator_colors ? style->indicator_fg : frame_overlay_color(f,style,0);
    uint32_t bg=style->has_indicator_colors ? style->indicator_bg : frame_overlay_color(f,style,12);
    for (int r=0;r<h;r++) {
        termole_cell *line=top+r*cols;
        if (r<padding+headers || r>=h-padding || bar) paint_strip(line,w,fg,bg);
        else {
            paint_strip(line,1,fg,bg);
            paint_strip(line+w-1,1,fg,bg);
        }
    }
    paint_strip(buttons+(p->accept ? button+1 : 0),button,
        style->has_search_colors[0] ? style->search_fg[0] : frame_overlay_color(f,style,0),
        style->has_search_colors[0] ? style->search_bg[0] : frame_overlay_color(f,style,3));
}

int paste_click(paste_prompt *p,int x,int y)
{
    if (!p->button || y!=p->row || x<p->left) return 0;
    x-=p->left;
    if (x<p->button) return -1;
    return x>p->button && x<=2*p->button;
}

int paste_pointer(paste_prompt *p,int x,int y,bool down)
{
    int hit=paste_click(p,x,y);
    int previous=p->pressed;
    p->pressed=down ? hit : 0;
    return !down && hit==previous ? hit : 0;
}

void paste_page(paste_prompt *p,bool forward)
{
    p->pressed=0;
    if (forward) {
        if (p->next<p->size) p->page=p->next;
    } else if (p->page && p->span>=2 && p->visible>0) {
        size_t at=0,previous=0;
        while (at<p->page) {
            previous=at;
            for (int i=0;i<p->visible && at<p->page;i++) {
                int width;
                at=preview_line(p,at,p->span,NULL,&width);
            }
        }
        p->page=previous;
    }
}
