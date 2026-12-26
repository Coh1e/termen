#define _WIN32_WINNT 0x0A00
#include "common/win_pipe_writer.h"
#include "common/diagnostic.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n",__LINE__,#x); return 1; } } while (0)
static unsigned char batch[LOG_PIPE_CAPACITY];

static DWORD WINAPI finish(void *arg)
{
    pipe_writer_finish(arg);
    return 0;
}

static int window_input(void)
{
    HANDLE read,write;
    CHECK(CreatePipe(&read,&write,NULL,4096));
    pipe_writer *p=pipe_writer_start(write,false);
    unsigned char first[]={0,255,128},received[6];
    CHECK(p && pipe_writer_enqueue(p,first,sizeof first));
    memset(first,0,sizeof first);
    CHECK(pipe_writer_enqueue(p,NULL,0));
    CHECK(pipe_writer_enqueue(p,"abc",3));
    DWORD n;
    for (DWORD offset=0;offset<sizeof received;offset+=n)
        CHECK(ReadFile(read,received+offset,sizeof received-offset,&n,NULL) && n);
    CHECK(!memcmp(received,"\x00\xff\x80" "abc",6));
    char *large=malloc(INPUT_PIPE_CAPACITY);
    CHECK(large);
    memset(large,'x',INPUT_PIPE_CAPACITY);
    ULONGLONG start=GetTickCount64();
    while (!pipe_writer_enqueue(p,large,INPUT_PIPE_CAPACITY)) {
        CHECK(GetTickCount64()-start<1000);
        Sleep(1);
    }
    free(large);
    CHECK(ReadFile(read,received,1,&n,NULL) && n==1 && received[0]=='x');
    CHECK(!pipe_writer_enqueue(p,"overflow",8));
    start=GetTickCount64();
    pipe_writer_stop(p);
    CHECK(GetTickCount64()-start<1000 && !pipe_writer_enqueue(p,"late",4));
    pipe_writer_finish(p);
    CloseHandle(write);
    CloseHandle(read);

    CHECK(CreatePipe(&read,&write,NULL,4096));
    CloseHandle(read);
    p=pipe_writer_start(write,false);
    CHECK(p && pipe_writer_enqueue(p,"first",5));
    start=GetTickCount64();
    while (pipe_writer_enqueue(p,"",0)) {
        CHECK(GetTickCount64()-start<1000);
        Sleep(1);
    }
    CHECK(!pipe_writer_enqueue(p,"second",6));
    pipe_writer_finish(p);
    CloseHandle(write);
    return 0;
}

int main(void)
{
    CHECK(!window_input());
    HANDLE read,write;
    CHECK(CreatePipe(&read,&write,NULL,4096));
    HANDLE original=GetStdHandle(STD_ERROR_HANDLE);
    CHECK(SetStdHandle(STD_ERROR_HANDLE,write));
    app_log_begin_pipe();
    app_log(APP_ERROR,"first\n");
    app_log(APP_ERROR,"second\n");
    app_log_finish_pipe();
    CHECK(SetStdHandle(STD_ERROR_HANDLE,original));
    unsigned char buf[4096];
    DWORD n;
    CHECK(ReadFile(read,buf,sizeof buf,&n,NULL) && n==13 && !memcmp(buf,"first\nsecond\n",n));

    pipe_writer *p=pipe_writer_start(write,true);
    CHECK(p);
    // Deliberately use non-divisors of both the ring and transfer size.
    for (unsigned pass=0;pass<5;pass++) {
        const size_t length=70001;
        for (size_t i=0;i<length;i++) batch[i]=(unsigned char)(i+pass);
        CHECK(pipe_writer_enqueue(p,batch,length));
        memset(batch,0,length);
        size_t offset=0;
        while (offset<length) {
            CHECK(ReadFile(read,buf,sizeof buf,&n,NULL) && n);
            for (DWORD i=0;i<n;i++) CHECK(buf[i]==(unsigned char)(offset+i+pass));
            offset+=n;
        }
        CHECK(offset==length);
    }
    for (size_t i=0;i<sizeof batch;i++) batch[i]=(unsigned char)(i/4096);
    CHECK(pipe_writer_enqueue(p,batch,4096*12));
    memset(batch,0,sizeof batch);
    HANDLE closer=CreateThread(NULL,0,finish,p,0,NULL);
    CHECK(closer);
    size_t received=0;
    while (received<4096*12) {
        Sleep(40);
        CHECK(ReadFile(read,buf,sizeof buf,&n,NULL) && n);
        for (DWORD i=0;i<n;i++) CHECK(buf[i]==(received+i)/4096);
        received+=n;
    }
    CHECK(WaitForSingleObject(closer,2000)==WAIT_OBJECT_0);
    CloseHandle(closer);

    p=pipe_writer_start(write,true);
    CHECK(p && pipe_writer_enqueue(p,batch,sizeof batch));
    CHECK(!pipe_writer_enqueue(p,"extra\n",6));
    CHECK(ReadFile(read,buf,1,&n,NULL) && n==1);
    CHECK(!pipe_writer_enqueue(p,"extra\n",6));
    ULONGLONG start=GetTickCount64();
    pipe_writer_finish(p);
    CHECK(GetTickCount64()-start<1500);
    CloseHandle(read);
    CloseHandle(write);

    CHECK(CreatePipe(&read,&write,NULL,4096));
    CHECK(SetStdHandle(STD_ERROR_HANDLE,write));
    app_log_begin_pipe();
    memset(batch,'x',sizeof batch-1);
    batch[sizeof batch-1]=0;
    app_log(APP_ERROR,"%s\n",(char *)batch);
    CHECK(ReadFile(read,buf,1,&n,NULL) && n==1 && buf[0]=='x');
    app_log(APP_ERROR,"extra\n");
    start=GetTickCount64();
    app_log_finish_pipe();
    CHECK(GetTickCount64()-start<1500);
    CHECK(SetStdHandle(STD_ERROR_HANDLE,original));
    CloseHandle(read);
    CloseHandle(write);

    CHECK(CreatePipe(&read,&write,NULL,4096));
    CloseHandle(read);
    p=pipe_writer_start(write,true);
    CHECK(p && pipe_writer_enqueue(p,"first",5));
    start=GetTickCount64();
    while (pipe_writer_enqueue(p,"",0)) {
        CHECK(GetTickCount64()-start<1500);
        Sleep(1);
    }
    CHECK(!pipe_writer_enqueue(p,"second",6));
    pipe_writer_finish(p);
    CloseHandle(write);
    return 0;
}
