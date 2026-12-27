#ifndef _WIN32
#define _GNU_SOURCE
#include <sys/mman.h>
#include <unistd.h>
#else
#include <windows.h>
#endif
#include "core/ascii.h"
#include <stdio.h>
#include <string.h>

int main(void)
{
    // An overread of even one byte at the end of a short span must fault.
#ifdef _WIN32
    SYSTEM_INFO info;
    GetSystemInfo(&info);
    size_t page=info.dwPageSize;
    char *p=VirtualAlloc(NULL,2*page,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    DWORD prior;
    if (!p || !VirtualProtect(p+page,page,PAGE_NOACCESS,&prior)) return 1;
#else
    long bytes=sysconf(_SC_PAGESIZE);
    if (bytes<128) return 1;
    size_t page=(size_t)bytes;
    char *p=mmap(NULL,2*page,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    if (p==MAP_FAILED || mprotect(p+page,page,PROT_NONE)) return 1;
#endif
    const char *names[]={"auto","scalar","sse2","avx2","neon"};
    for (int path=ASCII_AUTO;path<=ASCII_NEON;++path) {
        ascii_scan scan=ascii_scanner((ascii_path)path);
        if (!scan) {
            if (path<=ASCII_SCALAR) return 1;
            printf("%s unavailable\n",names[path]);
            continue;
        }
        for (size_t n=0;n<=96;++n) {
            char *s=p+page-n;
            memset(s,'~',n);
            if (scan(s,n)!=n) return 1;
            for (size_t offset=0;offset<n;++offset) {
                for (int c=0;c<256;++c) {
                    s[offset]=(char)c;
                    size_t want=c>=32 && c<=126 ? n : offset;
                    if (scan(s,n)!=want) {
                        fprintf(stderr,"%s length=%zu offset=%zu byte=%d\n",names[path],n,offset,c);
                        return 1;
                    }
                }
                s[offset]=' ';
            }
        }
        printf("%s passed\n",names[path]);
    }
#ifdef _WIN32
    return !VirtualFree(p,0,MEM_RELEASE);
#else
    return munmap(p,2*page)!=0;
#endif
}
