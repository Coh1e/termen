#include "core/unicode.h"
#include "core/utf8_encode.h"
#include "gui/find.h"
#include <stdio.h>

#define BREAK(cp) {cp,true},
#define JOIN(cp) {cp,false},
#define END {UINT32_MAX,false},
static const struct { uint32_t cp; bool separate; } cases[]={
#include "grapheme_cases.inc"
};

int grapheme_test(int argc,char **argv)
{
    unsigned count=0,failed=0;
    termole_grapheme state={0};
    char text[FIND_CAP];
    size_t size=0,start=0;
    for (size_t i=0;i<sizeof cases/sizeof *cases;++i) {
        if (cases[i].cp==UINT32_MAX) {
            const char *p=text;
            size_t left=size;
            termole_cell cell;
            for (size_t j=start;j<i;++j) {
                if (!cases[j].separate) continue;
                if (!find_cluster(&p,&left,&cell) || cell.codepoints[0]!=cases[j].cp) {
                    fprintf(stderr,"query boundary mismatch in case %u\n",count+1);
                    return 1;
                }
            }
            if (left) return 1;
            start=i+1;
            size=0;
            ++count;
            state=(termole_grapheme){0};
            continue;
        }
        if (size>sizeof text-4) return 1;
        size+=termole_utf8_encode(cases[i].cp,text+size);
        if (termole_grapheme_break(&state,cases[i].cp)!=cases[i].separate) {
            fprintf(stderr,"case %u before U+%04X expected %s\n",count+1,
                    (unsigned)cases[i].cp,cases[i].separate ? "break" : "join");
            ++failed;
        }
    }
    printf("%u Unicode grapheme cases, %u boundary errors\n",count,failed);
    return failed || count!=853;
}
