#ifndef _WIN32
#define _GNU_SOURCE
#include <sys/mman.h>
#include <unistd.h>
#else
#include <windows.h>
#endif
#include "core/ascii.h"
#include "gui/pixel_ops.h"
#include <stdio.h>
#include <string.h>

static int pixels(const pixel_ops *ops,uint32_t *end)
{
    // Source and destination end directly at the inaccessible page. In-place
    // operation also catches kernels which reprocess an overlapping tail.
    uint32_t expected[65],source[65];
    for (size_t n=0;n<=65;n++) {
        uint32_t *dst=end-n;
        dst[-1]=0xcafebabe;
        ops->fill(dst,n,0x338899aa);
        for (size_t i=0;i<n;i++) if (dst[i]!=0x338899aa) return 1;
        for (unsigned k=0;k<256;k++) {
            for (size_t i=0;i<n;i++)
                source[i]=(uint32_t)(i*0x43973375u+k*0x11f08901u);
            for (int mode=0;mode<2;mode++) {
                memcpy(dst,source,n*sizeof *dst);
                pixel_scalar.rgb30(expected,source,n,mode);
                ops->rgb30(dst,dst,n,mode);
                if (memcmp(expected,dst,n*sizeof *dst)) return 2;
                uint32_t bg=mode ? 0x1772ee : ((255-k)<<24)|(k*0x010101u);
                uint32_t fg=0x55ff07u^(k*0x010101u);
                memcpy(dst,source,n*sizeof *dst);
                pixel_scalar.ink(expected,source,n,bg,fg,mode);
                ops->ink(dst,dst,n,bg,fg,mode);
                if (memcmp(expected,dst,n*sizeof *dst)) return 3;
                ops->ink(dst,source,n,bg,fg,mode);
                if (memcmp(expected,dst,n*sizeof *dst)) return 5;
            }
            if (dst[-1]!=0xcafebabe) return 4;
        }
    }
    return 0;
}

int main(int argc,char **argv)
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
    int pixel_mode=argc==2 && !strcmp(argv[1],"pixels");
    for (int path=SIMD_AUTO;path<=SIMD_NEON;++path) {
        if (pixel_mode) {
            const pixel_ops *ops=pixel_ops_for((simd_path)path);
            if (simd_resolve((simd_path)path)==SIMD_AUTO) {
                if (ops!=&pixel_scalar) return 1;
                printf("%s unavailable, scalar fallback\n",names[path]);
                continue;
            }
            if (path!=SIMD_AUTO && path!=SIMD_SCALAR && ops==&pixel_scalar) return 1;
            int rc=pixels(ops,(uint32_t *)(p+page));
            if (rc) {
                fprintf(stderr,"%s pixel check %d failed\n",names[path],rc);
                return 1;
            }
            printf("%s pixels passed\n",names[path]);
            continue;
        }
        ascii_scan scan=ascii_scanner((simd_path)path);
        if (!scan) {
            if (path<=SIMD_SCALAR) return 1;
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
