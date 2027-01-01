#define _POSIX_C_SOURCE 200809L
#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#define PATH(s) L##s
#define env(k,v) _putenv_s(k,v)
typedef int address_size;
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <time.h>
#include <unistd.h>
#include <signal.h>
typedef int SOCKET;
typedef socklen_t address_size;
#define INVALID_SOCKET (-1)
#define closesocket close
#define PATH(s) s
#define env(k,v) setenv(k,v,1)
#endif
#include "host.h"
#include <string.h>
#include <stdlib.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"%s line %d: %s\n",mode,__LINE__,#x); return 1; } } while (0)
static int run(const char *mode)
{
    SOCKET server=socket(AF_INET,SOCK_STREAM,0);
    CHECK(server!=INVALID_SOCKET);
    struct sockaddr_in addr={0};
    addr.sin_family=AF_INET;
    addr.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    address_size len=sizeof addr;
    CHECK(!bind(server,(struct sockaddr *)&addr,len) && !listen(server,3));
    CHECK(!getsockname(server,(struct sockaddr *)&addr,&len));
    char port[16];
    snprintf(port,sizeof port,"%u",(unsigned)ntohs(addr.sin_port));
    CHECK(!env("TERMOLE_HTTP_PORT",port) && !env("TERMOLE_HTTP_MODE",mode));
    static startup_config cfg,next;
    script_host *host=NULL,*peer=NULL;
    script_io io={0};
    CHECK(config_prepare_live(PATH("http-script.lua"),NULL,NULL,&cfg,NULL,&host));
    script_bind(host,&cfg);
    CHECK(script_queue(host,"ready",80,24));
    script_tick(host,&io);
    CHECK(script_take(host,&next)==SCRIPT_NONE);
#ifdef _WIN32
    HANDLE handles[SCRIPT_HTTP_LIMIT];
    CHECK(script_http_handles(host,handles)==1);
    HANDLE pending=handles[0];
    CHECK(script_wait(host,5000)==5000 && WaitForSingleObject(pending,30)==WAIT_TIMEOUT);
#else
    CHECK(script_wait(host,5000)==16);
#endif
    SOCKET client=accept(server,NULL,NULL);
    CHECK(client!=INVALID_SOCKET);
    char request[4096]={0};
    int used=0;
    while (!strstr(request,"\r\n\r\n")) {
        int n=recv(client,request+used,sizeof request-1-used,0);
        CHECK(n>0);
        used+=n;
    }
    CHECK(strstr(request,"GET /probe?q=2 HTTP/")==request);
    if (!strcmp(mode,"failed_reload")) {
        const config_char *bad[]={PATH("http-reject.lua"),PATH("http-invalid.lua")};
        for (int i=0;i<2;i++) {
            next=cfg;
            CHECK(!config_prepare_live(bad[i],NULL,&cfg,&next,host,&peer) && !peer);
#ifdef _WIN32
            CHECK(script_http_handles(host,handles)==1 && handles[0]==pending);
#endif
            CHECK(script_queue(host,"focus",80,24));
            CHECK(script_shortcut(host,118,0));
            script_tick(host,&io);
            CHECK(script_take(host,&next)==SCRIPT_SETTINGS && next.scroll_multiplier==11+i);
            cfg=next;
        }
    }
    if (!strcmp(mode,"replace")) {
#ifdef _WIN32
        HANDLE done,here=GetCurrentProcess();
        CHECK(DuplicateHandle(here,pending,here,&done,SYNCHRONIZE,FALSE,0));
#endif
        CHECK(config_prepare_live(PATH("http-replace.lua"),NULL,&cfg,&next,host,&peer));
        script_close(host);
        host=peer;
        cfg=next;
        script_bind(host,&cfg);
        CHECK(script_queue(host,"reload",80,24));
        script_tick(host,&io);
        CHECK(script_take(host,&next)==SCRIPT_SETTINGS && next.scroll_multiplier==7);
#ifndef _WIN32
        CHECK(!shutdown(client,SHUT_WR));
        CHECK(recv(client,request,sizeof request,0)==0);
#endif
        closesocket(client);
#ifdef _WIN32
        CHECK(WaitForSingleObject(done,5000)==WAIT_OBJECT_0);
        CloseHandle(done);
#endif
    } else {
        const char ok[]="HTTP/1.1 404 Not Found\r\nContent-Length: 3\r\nConnection: close\r\n\r\n\0\xff" "A";
        const char *message=ok;
        int size=sizeof ok-1;
        if (!strcmp(mode,"failure")) message="HTTP/1.1 99999 Broken\r\n\r\n";
        if (!strcmp(mode,"truncated")) message="HTTP/1.1 200 OK\r\nContent-Length: 12\r\n\r\nabc";
        if (!strcmp(mode,"limit")) message="HTTP/1.1 200 OK\r\nContent-Length: 4194305\r\n\r\n";
        if (message!=ok) size=(int)strlen(message);
        CHECK(send(client,message,size,0)==size);
        if (!strcmp(mode,"limit")) {
            static char block[16384];
            for (int left=4194305;left>0;) {
                int n=send(client,block,left>16384 ? 16384 : left,0);
                CHECK(n>0);
                left-=n;
            }
        }
        closesocket(client);
#ifdef _WIN32
        CHECK(WaitForSingleObject(pending,5000)==WAIT_OBJECT_0);
#else
        struct timespec delay={0,5000000};
        for (int i=0;i<1000 && script_wait(host,5000);i++) nanosleep(&delay,NULL);
#endif
        CHECK(!script_wait(host,5000));
        script_tick(host,&io);
        CHECK(script_take(host,&next)==SCRIPT_SETTINGS && next.scroll_multiplier==8);
    }
    CHECK(script_wait(host,5000)==5000);
#ifdef _WIN32
    CHECK(!script_http_handles(host,handles));
#endif
    script_close(host);
    closesocket(server);
    return 0;
}

int main(void)
{
#ifdef _WIN32
    WSADATA data;
    if (WSAStartup(MAKEWORD(2,2),&data)) return 1;
#else
    signal(SIGPIPE,SIG_IGN);
#endif
    const char *modes[]={"response","failure","truncated","limit","replace","failed_reload"};
    for (int i=0;i<6;i++) if (run(modes[i])) return 1;
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}
