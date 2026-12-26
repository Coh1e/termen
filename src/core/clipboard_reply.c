#include "core/clipboard.h"
#include <stdlib.h>
#include <string.h>

char *osc52_reply(char target,int bell,const char *text,size_t size,size_t *written)
{
    static const char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    *written=0;
    if (size>65536 || (!text && size) || (target!='c' && target!='p' && target!='s')) return NULL;
    char *out=malloc(9+4*((size+2)/3));
    if (!out) return NULL;
    memcpy(out,"\033]52;c;",7);
    out[5]=target;
    size_t n=7;
    for (size_t i=0;i<size;i+=3) {
        unsigned v=(unsigned char)text[i]<<16;
        if (i+1<size) v|=(unsigned char)text[i+1]<<8;
        if (i+2<size) v|=(unsigned char)text[i+2];
        out[n++]=alphabet[v>>18];
        out[n++]=alphabet[(v>>12)&63];
        out[n++]=i+1<size ? alphabet[(v>>6)&63] : '=';
        out[n++]=i+2<size ? alphabet[v&63] : '=';
    }
    if (bell) out[n++]='\a';
    else { out[n++]='\033'; out[n++]='\\'; }
    *written=n;
    return out;
}
