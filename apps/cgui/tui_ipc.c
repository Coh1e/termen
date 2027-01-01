#define _POSIX_C_SOURCE 200809L
#include "tui_ipc.h"
#include "pipe_job.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#else
#include <poll.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

/* Both endpoints use the same executable and native byte order. Each
 * direction has one writer. No endpoint listens on a public address. */
enum { LIMIT=4*1024*1024, CHUNK=16384, STALL_MS=3000 };
struct tui_link {
    pipe_job *job;
    size_t queued, capacity, received;
    char *queue;
    char buffer[sizeof(tui_header)+CHUNK];
    uint64_t last;
};

tui_link *tui_connect(void)
{
#ifdef _WIN32
    wchar_t wide[32768];
    DWORD n=GetModuleFileNameW(NULL,wide,ARRAYSIZE(wide));
    char path[32768*3];
    if (!n || n>=ARRAYSIZE(wide) ||
        !WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide,-1,path,sizeof path,NULL,NULL)) return NULL;
#elif defined(__APPLE__)
    char path[4096];
    uint32_t size=sizeof path;
    if (_NSGetExecutablePath(path,&size)) return NULL;
#else
    const char *path="/proc/self/exe";
#endif
    size_t cap=strlen(path)+32;
    char *command=malloc(cap);
    if (!command) return NULL;
    snprintf(command,cap,"\"%s\" --termen-lua-worker",path);
    tui_link *link=calloc(1,sizeof *link);
    if (link) link->job=stream_start(command,NULL);
    free(command);
    if (!link || !link->job) { free(link); return NULL; }
    return link;
}

void tui_disconnect(tui_link *link)
{
    if (!link) return;
    process_close(link->job);
    free(link->queue);
    free(link);
}

bool tui_writable(const tui_link *link)
{
    return link->queued<LIMIT/2;
}

bool tui_enqueue(tui_link *link,unsigned type,int x,int y,const char *data,size_t size)
{
    if (size>LIMIT-sizeof(tui_header) || link->queued>LIMIT-sizeof(tui_header)-size) return false;
    tui_header h={(uint32_t)size,type,x,y};
    size_t used=link->queued+sizeof h+size;
    if (used>link->capacity) {
        size_t cap=used>LIMIT/2 ? LIMIT : used*2;
        void *p=realloc(link->queue,cap);
        if (!p) return false;
        link->queue=p;
        link->capacity=cap;
    }
    memcpy(link->queue+link->queued,&h,sizeof h);
    if (size) memcpy(link->queue+link->queued+sizeof h,data,size);
    link->queued=used;
    return true;
}

static bool consume(tui_link *link,const unsigned char *p,size_t n,void *ctx,tui_receive receive)
{
    while (n) {
        tui_header h;
        size_t need=sizeof h;
        if (link->received>=sizeof h) {
            memcpy(&h,link->buffer,sizeof h);
            need+=h.size;
        }
        size_t take=need-link->received;
        if (take>n) take=n;
        memcpy(link->buffer+link->received,p,take);
        link->received+=take;
        p+=take;
        n-=take;
        if (link->received<sizeof h) continue;
        memcpy(&h,link->buffer,sizeof h);
        if (h.size>CHUNK || h.type>TUI_EXIT) return false;
        if (link->received==sizeof h+h.size) {
            if (!receive(ctx,&h,link->buffer+sizeof h)) return false;
            link->received=0;
        }
    }
    return true;
}

bool tui_service(tui_link *link,void *ctx,tui_receive receive,uint64_t now)
{
    if (!link->last) link->last=now;
    process_result r;
    for (unsigned i=0;i<32 && process_poll(link->job,&r);++i) {
        if (r.err.size) {
            tui_header h={(uint32_t)r.err.size,TUI_DIAGNOSTIC,0,0};
            if (!receive(ctx,&h,(const char *)r.err.bytes)) return false;
        }
        if (r.out.size) {
            link->last=now;
            if (!consume(link,r.out.bytes,r.out.size,ctx,receive)) return false;
        }
        if (r.done || (r.error && strcmp(r.error,"WriteFailed"))) return false;
    }
    if (link->queued) {
        int rc=stream_write(link->job,link->queue,link->queued,false);
        if (rc>0) link->queued=0;
        if (rc < -1) return false;
    }
    return now-link->last<STALL_MS;
}

bool tui_emit(unsigned type,int x,const void *data,size_t size)
{
    const char *p=data;
    do {
        size_t n=size>CHUNK ? CHUNK : size;
        tui_header h={(uint32_t)n,type,x,0};
        if (fwrite(&h,1,sizeof h,stdout)!=sizeof h || (n && fwrite(p,1,n,stdout)!=n)) return false;
        if (n) p+=n;
        size-=n;
    } while (size);
    return !fflush(stdout);
}

int tui_receive_input(tui_header *h,char **bytes,int timeout)
{
    *bytes=NULL;
#ifdef _WIN32
    HANDLE input=GetStdHandle(STD_INPUT_HANDLE);
    DWORD n=0;
    if (!PeekNamedPipe(input,NULL,0,NULL,&n,NULL)) return -1;
    if (!n) { if (timeout) Sleep(timeout); return 0; }
#else
    struct pollfd fd={STDIN_FILENO,POLLIN,0};
    int ready=poll(&fd,1,timeout);
    if (ready<0 && errno==EINTR) return 0;
    if (ready<=0) return ready;
#endif
    if (fread(h,1,sizeof *h,stdin)!=sizeof *h || h->size>LIMIT) return -1;
    char *p=calloc(1,h->size+sizeof(tui_char));
    if (!p || fread(p,1,h->size,stdin)!=h->size) { free(p); return -1; }
    *bytes=p;
    return 1;
}

#ifndef _WIN32
int tui_link_fd(tui_link *link) { return stream_output_fd(link->job); }
#endif
