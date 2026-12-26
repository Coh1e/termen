#pragma once
#include <termole/core.h>
#include <stdbool.h>

typedef struct {
    char *text;
    size_t size, page, next;
    int left, row, button, pressed, span, visible, width, lines;
    bool accept;
    char osc52_target;
    bool osc52_bell;
    uint64_t osc52_epoch;
} paste_prompt;

enum paste_result { PASTE_ERROR, PASTE_CONFIRM, PASTE_READY };
enum paste_result paste_encode(const char *text, size_t size, bool bracketed, bool confirmed,
                               char *out, size_t capacity, size_t *written);
uint32_t paste_preview_character(uint32_t cp);
void paste_clear(paste_prompt *prompt);
void paste_draw(paste_prompt *prompt, termole_frame *frame, const termole_style *style);
int paste_click(paste_prompt *prompt, int column, int row);
int paste_pointer(paste_prompt *prompt, int column, int row, bool down);
void paste_page(paste_prompt *prompt, bool forward);
