#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "gui/link_mode.h"
#include "core/unicode.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

static bool local_host(const char *host,size_t len)
{
    if (!len || (len==9 && !memcmp(host,"localhost",9))) return true;
    char name[256]={0};
#ifdef _WIN32
    DWORD size=sizeof name;
    if (!GetComputerNameA(name,&size)) return false;
#else
    if (gethostname(name,sizeof name-1)) return false;
#endif
    return strlen(name)==len && !memcmp(name,host,len);
}

static int nibble(unsigned char c)
{
    if (c>='0' && c<='9') return c-'0';
    if (c>='a' && c<='f') return c-'a'+10;
    if (c>='A' && c<='F') return c-'A'+10;
    return -1;
}

/* Decode only the copy payload. Never turn escaped controls into input
 * or modify the original label, preview or command argument. */
char *link_local_path(const char *uri)
{
    if (strncmp(uri,"file://",7)) return NULL;
    const char *host=uri+7,*path=host+strcspn(host,"/?#");
    if (*path!='/') return NULL;
    const char *at=memchr(host,'@',(size_t)(path-host));
    if (at) {
        if (at==host || at+1==path) return NULL;
        host=at+1;
    }
    if (!local_host(host,(size_t)(path-host))) return NULL;
    size_t length=strcspn(path,"?#");
    char *text=malloc(length+1);
    if (!text) return NULL;
    size_t n=0;
    for (size_t i=0;i<length;i++) {
        unsigned char ch=path[i];
        if (ch=='%' && length-i>=3) {
            int high=nibble(path[i+1]),low=nibble(path[i+2]);
            if (high>=0 && low>=0) {
                ch=(unsigned char)(high*16+low);
                i+=2;
            }
        }
        text[n++]=(char)ch;
    }
    text[n]=0;
    const char *data=text;
    termole_utf8_decoder decoder={0};
    while (n) {
        uint32_t cp;
        if (!termole_utf8_next(&decoder,&data,&n,&cp) || decoder.malformed ||
            cp<32 || (cp>=127 && cp<=159) || cp==0x2028 || cp==0x2029) {
            free(text);
            return NULL;
        }
    }
    return text;
}
