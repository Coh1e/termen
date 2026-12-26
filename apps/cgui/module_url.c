#include "module_url.h"
#include "core/unicode.h"
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define equal_prefix _strnicmp
#else
#include <strings.h>
#define equal_prefix strncasecmp
#endif

bool module_utf8(const char *text,size_t length)
{
    termole_utf8_decoder state={0};
    uint32_t cp;
    while (length)
        if (!termole_utf8_next(&state,&text,&length,&cp) || state.malformed) return false;
    return true;
}

static bool letter(unsigned char c)
{
    return (c>='A' && c<='Z') || (c>='a' && c<='z');
}

static bool simple(unsigned char c)
{
    return letter(c) || (c>='0' && c<='9') || c=='-' || c=='_' || c=='.';
}

char *module_url(const char *path)
{
    const char *prefix="file://";
    bool drive=false;
#ifdef _WIN32
    if (!equal_prefix(path,"//?/UNC/",8)) path+=8;
    else if (!strncmp(path,"//",2) && strncmp(path,"//?/",4)) path+=2;
    else {
        if (!strncmp(path,"//?/",4)) path+=4;
        drive=true;
        prefix="file:///";
    }
#endif
    size_t length=strlen(path);
    if (length>(SIZE_MAX-9)/3) return NULL;
    char *url=malloc(9+length*3);
    if (!url) return NULL;
    strcpy(url,prefix);
    size_t n=strlen(prefix);
    static const char hex[]="0123456789ABCDEF";
    for (size_t i=0;i<length;++i) {
        unsigned char c=(unsigned char)path[i];
        if (simple(c) || c=='~' || c=='/' || (drive && i==1 && c==':')) url[n++]=(char)c;
        else {
            url[n++]='%';
            url[n++]=hex[c>>4];
            url[n++]=hex[c&15];
        }
    }
    url[n]=0;
    return url;
}

static int digit(unsigned char c)
{
    if (c>='0' && c<='9') return c-'0';
    if (c>='a' && c<='f') return c-'a'+10;
    if (c>='A' && c<='F') return c-'A'+10;
    return -1;
}

char *module_path(const char *url)
{
    if (equal_prefix(url,"file://",7)) return NULL;
    const char *host=url+7,*p=strchr(host,'/');
    if (!p) return NULL;
    size_t len=(size_t)(p-host);
    bool local=len==9 && !equal_prefix(host,"localhost",9);
#ifdef _WIN32
    ++p;
    bool drive=letter(p[0]) && p[1]==':' && p[2]=='/';
    bool unc=len && !(local && drive);
    if (unc) {
        if (drive || !*p || *p=='/' || (len==1 && *host=='.') ||
            (len==2 && !memcmp(host,"..",2))) return NULL;
        for (size_t i=0;i<len;++i) if (!simple(host[i])) return NULL;
    } else if (!drive) return NULL;
#else
    if ((len && !local) || p[1]=='/') return NULL;
#endif
    char *path=malloc(strlen(url)+1);
    if (!path) return NULL;
    size_t n=0;
#ifdef _WIN32
    if (unc) {
        memcpy(path,"//",2);
        memcpy(path+2,host,len);
        n=len+2;
        path[n++]='/';
    }
#endif
    while (*p) {
        unsigned char c=(unsigned char)*p++;
        if (c=='?' || c=='#' || c=='\\') goto invalid;
        if (c=='%') {
            if (!p[0] || !p[1]) goto invalid;
            int hi=digit(p[0]),lo=digit(p[1]);
            if (hi<0 || lo<0) goto invalid;
            c=(unsigned char)(hi*16+lo);
            if (c=='/') goto invalid;
            p+=2;
        }
        if (c<32 || c==127) goto invalid;
#ifdef _WIN32
        if (strchr("\\?*\"<>|",c) || (c==':' && (unc || n!=1))) goto invalid;
#endif
        path[n++]=(char)c;
    }
    path[n]=0;
    if (module_utf8(path,n)) return path;
invalid:
    free(path);
    return NULL;
}
