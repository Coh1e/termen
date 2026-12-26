#ifndef _WIN32
#define _GNU_SOURCE
#include <unistd.h>
#include <errno.h>
#else
#include <windows.h>
#include <bcrypt.h>
#endif
#include "notice_file.h"
#include <stdlib.h>
#include <string.h>

void notice_file_clear(notice_file *file)
{
    if (file->temporary) {
#ifdef _WIN32
        wchar_t path[MAX_PATH];
        if (MultiByteToWideChar(CP_UTF8,0,file->name,-1,path,MAX_PATH)) DeleteFileW(path);
#else
        unlink(file->name);
#endif
    }
    *file=(notice_file){0};
}

void notice_file_set(notice_file *file,const notice_icon *icon)
{
    notice_file_clear(file);
    if (!icon) return;
    if (!icon->size) {
        strcpy(file->name,icon->symbol);
        return;
    }
#ifdef _WIN32
    wchar_t path[MAX_PATH];
    DWORD n=GetTempPathW(MAX_PATH,path);
    unsigned char random[16];
    if (!n || n>MAX_PATH-48 ||
        BCryptGenRandom(NULL,random,sizeof random,BCRYPT_USE_SYSTEM_PREFERRED_RNG)) return;
    wcscpy(path+n,L"termole-");
    n+=8;
    for (unsigned i=0;i<sizeof random;++i) {
        const wchar_t *hex=L"0123456789abcdef";
        path[n++]=hex[random[i]>>4];
        path[n++]=hex[random[i]&15];
    }
    wcscpy(path+n,L".png");
    if (!WideCharToMultiByte(CP_UTF8,0,path,-1,file->name,sizeof file->name,NULL,NULL)) return;
    HANDLE h=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_TEMPORARY,NULL);
    if (h==INVALID_HANDLE_VALUE) { file->name[0]=0; return; }
    DWORD wrote;
    bool ok=WriteFile(h,icon->png,(DWORD)icon->size,&wrote,NULL) && wrote==icon->size;
    if (!CloseHandle(h)) ok=false;
#else
    strcpy(file->name,"/tmp/termole-XXXXXX.png");
    int fd=mkstemps(file->name,4);
    if (fd<0) { file->name[0]=0; return; }
    size_t pos=0;
    while (pos<icon->size) {
        ssize_t n=write(fd,icon->png+pos,icon->size-pos);
        if (n<0 && errno==EINTR) continue;
        if (n<=0) break;
        pos+=(size_t)n;
    }
    bool ok=close(fd)==0 && pos==icon->size;
#endif
    file->temporary=true;
    if (!ok) notice_file_clear(file);
}
