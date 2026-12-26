#include "http_task.h"
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <wchar.h>
#include <winhttp.h>
#else
#include <curl/curl.h>
#include <pthread.h>
#endif

struct http_task {
    atomic_int refs;
    atomic_bool canceled,done;
    http_result result;
    size_t capacity;
#ifdef _WIN32
    HANDLE event;
    wchar_t host[8193],path[8194];
    INTERNET_PORT port;
    bool secure;
#else
    bool secure;
    char url[8193];
#endif
};

static atomic_int workers;

static void release(http_task *t)
{
    if (atomic_fetch_sub(&t->refs,1)!=1) return;
#ifdef _WIN32
    if (t->event) CloseHandle(t->event);
#endif
    free(t->result.body);
    free(t);
}

void http_cancel(http_task *t)
{
    atomic_store(&t->canceled,true);
    release(t);
}

const http_result *http_poll(http_task *t)
{
    return atomic_load(&t->done) ? &t->result : NULL;
}

static bool append(http_task *t,const void *data,size_t n)
{
    http_result *r=&t->result;
    if (atomic_load(&t->canceled)) return false;
    if (!n) return true;
    if (n>4*1024*1024-r->size) { r->error="ResponseTooLarge"; return false; }
    if (r->size+n>t->capacity) {
        size_t cap=t->capacity ? t->capacity : 16384;
        while (cap<r->size+n) cap*=2;
        void *p=realloc(r->body,cap);
        if (!p) { r->error="OutOfMemory"; return false; }
        r->body=p;
        t->capacity=cap;
    }
    memcpy(r->body+r->size,data,n);
    r->size+=n;
    return true;
}

#ifdef _WIN32
void *http_event(http_task *t) { return t->event; }

static bool prepare(http_task *t,const char *url)
{
    wchar_t wide[8193];
    if (!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,url,-1,wide,8193)) return false;
    URL_COMPONENTS u={0};
    u.dwStructSize=sizeof u;
    u.dwHostNameLength=u.dwUrlPathLength=u.dwExtraInfoLength=1;
    u.dwUserNameLength=u.dwPasswordLength=1;
    if (!WinHttpCrackUrl(wide,0,0,&u) || !u.dwHostNameLength ||
        u.dwUserNameLength || u.dwPasswordLength ||
        (u.nScheme!=INTERNET_SCHEME_HTTP && u.nScheme!=INTERNET_SCHEME_HTTPS)) return false;
    memcpy(t->host,u.lpszHostName,u.dwHostNameLength*sizeof(wchar_t));
    if (u.dwUrlPathLength) memcpy(t->path,u.lpszUrlPath,u.dwUrlPathLength*sizeof(wchar_t));
    else t->path[0]=L'/';
    if (u.dwExtraInfoLength) {
        size_t n=0;
        while (n<u.dwExtraInfoLength && u.lpszExtraInfo[n]!=L'#') n++;
        memcpy(t->path+wcslen(t->path),u.lpszExtraInfo,n*sizeof(wchar_t));
    }
    t->secure=u.nScheme==INTERNET_SCHEME_HTTPS;
    t->port=u.nPort;
    t->event=CreateEventW(NULL,TRUE,FALSE,NULL);
    return t->event!=NULL;
}

static const char *fetch(http_task *t)
{
    HINTERNET session=WinHttpOpen(L"Termole",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,NULL,NULL,0);
    if (!session) return "HttpOpen";
    HINTERNET connection=NULL,request=NULL;
    const char *error="HttpTimeouts";
    if (!WinHttpSetTimeouts(session,5000,5000,5000,10000)) goto end;
    error="HttpConnect";
    connection=WinHttpConnect(session,t->host,t->port,0);
    if (!connection) goto end;
    error="HttpRequest";
    request=WinHttpOpenRequest(connection,L"GET",t->path,NULL,NULL,NULL,t->secure ? WINHTTP_FLAG_SECURE : 0);
    if (!request) goto end;
    error="HttpSend";
    if (atomic_load(&t->canceled) || !WinHttpSendRequest(request,NULL,0,NULL,0,0,0)) goto end;
    error="HttpReceive";
    if (atomic_load(&t->canceled) || !WinHttpReceiveResponse(request,NULL)) goto end;
    DWORD code,size=sizeof code;
    error="HttpStatus";
    if (!WinHttpQueryHeaders(request,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,NULL,&code,&size,NULL)
        || code<100 || code>599) goto end;
    t->result.status=code;
    DWORD length=0;
    size=sizeof length;
    bool known=WinHttpQueryHeaders(request,WINHTTP_QUERY_CONTENT_LENGTH|WINHTTP_QUERY_FLAG_NUMBER,NULL,&length,&size,NULL);
    error="HttpRead";
    while (!atomic_load(&t->canceled)) {
        uint8_t buf[16384];
        DWORD n;
        if (!WinHttpReadData(request,buf,sizeof buf,&n)) break;
        if (!n) {
            if (!known || length==t->result.size) error=NULL;
            break;
        }
        if (!append(t,buf,n)) break;
    }
end:
    if (request) WinHttpCloseHandle(request);
    if (connection) WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);
    return error;
}
#else
static pthread_once_t once=PTHREAD_ONCE_INIT;
static bool initialized;
static void init_curl(void) { initialized=curl_global_init(CURL_GLOBAL_DEFAULT)==CURLE_OK; }

static bool prepare(http_task *t,const char *url)
{
    pthread_once(&once,init_curl);
    if (!initialized) return false;
    CURLU *u=curl_url();
    if (!u) return false;
    char *scheme=NULL;
    bool valid=!curl_url_set(u,CURLUPART_URL,url,CURLU_DISALLOW_USER) &&
               !curl_url_get(u,CURLUPART_SCHEME,&scheme,0) &&
               (!strcmp(scheme,"http") || !strcmp(scheme,"https"));
    if (valid) t->secure=!strcmp(scheme,"https");
    curl_free(scheme);
    curl_url_cleanup(u);
    if (valid) strcpy(t->url,url);
    return valid;
}

static size_t receive(char *data,size_t size,size_t count,void *opaque)
{
    return append(opaque,data,size*count) ? size*count : 0;
}

static const char *fetch(http_task *t)
{
    CURL *c=curl_easy_init();
    if (!c) return "HttpOpen";
    const char *error="HttpRequest";
    long status=0;
    if (curl_easy_setopt(c,CURLOPT_URL,t->url) ||
        curl_easy_setopt(c,CURLOPT_USERAGENT,"Termole") ||
        curl_easy_setopt(c,CURLOPT_NOSIGNAL,1L) ||
        curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT,5L) ||
        curl_easy_setopt(c,CURLOPT_TIMEOUT,20L) ||
        curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,receive) ||
        curl_easy_setopt(c,CURLOPT_WRITEDATA,t) ||
        curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,1L) ||
        curl_easy_setopt(c,CURLOPT_MAXREDIRS,10L) ||
#if LIBCURL_VERSION_NUM >= 0x075500
        curl_easy_setopt(c,CURLOPT_REDIR_PROTOCOLS_STR,t->secure ? "https" : "http,https")
#else
        curl_easy_setopt(c,CURLOPT_REDIR_PROTOCOLS,(long)(t->secure ? CURLPROTO_HTTPS : CURLPROTO_HTTP|CURLPROTO_HTTPS))
#endif
    ) goto end;
    error="HttpReceive";
    if (!curl_easy_perform(c) && !curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&status) &&
        status>=100 && status<=599) {
        t->result.status=(unsigned)status;
        error=NULL;
    }
end:
    curl_easy_cleanup(c);
    return error;
}
#endif

#ifdef _WIN32
static DWORD WINAPI worker(void *opaque)
#else
static void *worker(void *opaque)
#endif
{
    http_task *t=opaque;
    const char *error=atomic_load(&t->canceled) ? "Cancelled" : fetch(t);
    if (error || t->result.error) {
        if (!t->result.error) t->result.error=error;
        t->result.size=t->result.status=0;
    }
    atomic_store(&t->done,true);
#ifdef _WIN32
    SetEvent(t->event);
#endif
    release(t);
    atomic_fetch_sub(&workers,1);
    return 0;
}

http_task *http_start(const char *url,size_t length)
{
    if (!url || !length || length>8192 || url[length]) return NULL;
    for (size_t i=0;i<length;i++)
        if ((unsigned char)url[i]<=32 || url[i]==127 || url[i]=='\\') return NULL;
    const char *sep=strstr(url,"://");
    if (!sep || !sep[3] || strchr("/?#",sep[3])) return NULL;
    http_task *t=calloc(1,sizeof *t);
    if (!t) return NULL;
    atomic_init(&t->refs,1);
    atomic_init(&t->done,false);
    atomic_init(&t->canceled,false);
    if (!prepare(t,url)) { release(t); return NULL; }
    if (atomic_fetch_add(&workers,1)<32) {
        atomic_fetch_add(&t->refs,1);
#ifdef _WIN32
        HANDLE thread=CreateThread(NULL,0,worker,t,0,NULL);
        if (thread) { CloseHandle(thread); return t; }
#else
        pthread_t thread;
        if (!pthread_create(&thread,NULL,worker,t)) { pthread_detach(thread); return t; }
#endif
        release(t);
    }
    atomic_fetch_sub(&workers,1);
    release(t);
    return NULL;
}
