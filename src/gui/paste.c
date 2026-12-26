#include "gui/paste.h"
#include "core/unicode.h"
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

void paste_draw(paste_prompt *p, termole_frame *f)
{
    if (!p->text || !f->columns || !f->rows) return;
    f->cursor_visible = 0;
    int w = f->columns < 76 ? f->columns : 76;
    int h = f->rows < 16 ? f->rows : 16;
    int x = (f->columns - w) / 2, y = (f->rows - h) / 2;
    p->button = h > 2 ? w / 2 : 0;
    p->left = x;
    p->row = y + h - 1;
    termole_cell *top = f->cells + y * f->columns + x;
    for (int r = 0; r < h; ++r) {
        termole_cell *line = top + r * f->columns;
        if (x && line->continuation) cell(line - 1, ' ', 1, false);
        if (x + w < f->columns && line[w].continuation) cell(line + w, ' ', 1, false);
        for (int i = 0; i < w; ++i) cell(line + i, ' ', 1, r == 0);
    }
    const char *s = p->text + p->page;
    size_t left = p->size - p->page;
    int r = 1, col = 0;
    termole_utf8_decoder decoder = {0};
    while (r < h - 1 && left) {
        size_t before = left;
        uint32_t cp;
        if (!termole_utf8_next(&decoder, &s, &left, &cp)) break;
        if (cp == '\r' || cp == '\n') {
            if (cp == '\r' && left && *s == '\n') { ++s; --left; }
            ++r;
            col = 0;
            continue;
        }
        if (cp == '\t') cp = 0x2192;
        int width = termole_codepoint_width(cp);
        if (width <= 0 || width > w) continue;
        if (col + width > w) { col = 0; ++r; }
        if (r >= h - 1) { left = before; break; }
        termole_cell *c = top + r * f->columns + col;
        cell(c, cp, width, false);
        if (width == 2) cell(c + 1, 0, 0, false);
        col += width;
    }
    p->next = p->size - left;
    char title[96];
    snprintf(title, sizeof title, " Paste?  %zu/%zu bytes   PgDn: next   Home: first   Esc: cancel", p->next, p->size);
    if (p->osc52_target)
        snprintf(title,sizeof title," Share %s?  Esc: cancel",p->osc52_target=='c' ? "clipboard" : "primary");
    label(top, w, title, true);
    termole_cell *bottom = top + (h - 1) * f->columns;
    label(bottom, p->button, "[ Cancel ]", !p->accept);
    if (h > 2 && w >= 20) label(bottom + p->button, p->button, p->osc52_target ? "[ Allow ]" : "[ Paste ]", p->accept);
    else p->accept = false;
}

int paste_click(paste_prompt *p, int x, int y)
{
    if (y != p->row || x < p->left) return 0;
    x -= p->left;
    if (x < p->button && x < 10) return -1;
    return p->button >= 10 && x >= p->button && x < p->button + 9;
}

void paste_page(paste_prompt *p, bool forward)
{
    if (!forward) p->page = 0;
    else if (p->next < p->size) p->page = p->next;
}
