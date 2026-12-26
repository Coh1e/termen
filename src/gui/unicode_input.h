#pragma once
#include <stdbool.h>
#include <termole/core.h>
#include "core/utf8_encode.h"

static inline bool unicode_scalar(uint32_t value)
{
    return value<=0x10ffff && (value<0xd800 || value>0xdfff);
}

/* The caller consumes the key even if no bytes are produced. U+0000 is
   one byte, distinct from an empty or cancelled entry. */
static inline size_t unicode_press(termole_unicode_input *entry,unsigned key,bool ctrl,char bytes[4])
{
    if (!entry->active) return 0;
    if (key==27 || key=='Q' || (ctrl && (key=='C' || key=='D' || key=='G'))) {
        entry->active=0;
    } else if (key==13 || key==32) {
        entry->active=0;
        if (entry->digits && unicode_scalar(entry->value))
            return termole_utf8_encode(entry->value,bytes);
    } else if (key==8) {
        if (entry->digits) --entry->digits;
        entry->value>>=4;
    } else if (entry->digits<6) {
        unsigned digit;
        if (key>='0' && key<='9') digit=key-'0';
        else if (key>='A' && key<='F') digit=key-'A'+10;
        else if (key>=96 && key<=105) digit=key-96;
        else return 0;
        entry->value=(entry->value<<4)|digit;
        ++entry->digits;
    }
    return 0;
}
