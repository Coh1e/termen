#include "common/diagnostic.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

static _Thread_local bool colorize;
#ifdef _WIN32
#include "win_pipe_writer.h"
static _Thread_local HANDLE console,redirected;
static _Thread_local pipe_writer *writer;

void app_log_begin_pipe(void)
{
    HANDLE err=GetStdHandle(STD_ERROR_HANDLE);
    redirected=GetFileType(err)==FILE_TYPE_PIPE ? err : NULL;
}

bool app_log_pipe_record(const void *bytes,size_t size)
{
    if (!redirected) return false;
    if (!writer) writer=pipe_writer_start(redirected,true);
    // A full or broken diagnostic stream drops a whole record. Never fall
    // back to a blocking write on the window thread.
    pipe_writer_enqueue(writer,bytes,size);
    return true;
}

void app_log_finish_pipe(void)
{
    pipe_writer_finish(writer);
    writer=NULL;
    redirected=NULL;
}
#endif

static _Thread_local app_log_level threshold=APP_WARNING;
static _Thread_local app_log_sink receiver;
static _Thread_local void *target;

void app_log_route(app_log_sink sink,void *context)
{
    receiver=sink;
    target=context;
}

bool app_log_auto_color(void)
{
#ifdef _WIN32
    DWORD mode;
    WCHAR probe[1];
    HANDLE err=GetStdHandle(STD_ERROR_HANDLE);
    return !redirected && GetFileType(err)==FILE_TYPE_CHAR && GetConsoleMode(err,&mode) &&
           (mode&ENABLE_VIRTUAL_TERMINAL_PROCESSING) &&
           !GetEnvironmentVariableW(L"NO_COLOR",probe,1);
#else
    const char *no_color=getenv("NO_COLOR");
    return isatty(STDERR_FILENO) && (!no_color || !*no_color);
#endif
}

void app_log_color(bool enabled)
{
    colorize=enabled;
#ifdef _WIN32
    // Probe before a redirected child can stall the shared stream.
    DWORD mode;
    HANDLE err=GetStdHandle(STD_ERROR_HANDLE);
    console=!receiver && !redirected && GetFileType(err)==FILE_TYPE_CHAR && GetConsoleMode(err,&mode) ? err : NULL;
#endif
}

void app_log_threshold(app_log_level level) { threshold=level; }

void app_log(app_log_level level,const char *format,...)
{
    if (level>threshold) return;
    va_list args;
    va_start(args,format);
    const char *prefix="";
    if (colorize && !strncmp(format,"termen:",sizeof("termen:")-1)) {
        prefix=level==APP_ERROR ? "\033[31mtermen:\033[0m" :
               level==APP_WARNING ? "\033[33mtermen:\033[0m" : "\033[36mtermen:\033[0m";
        format+=sizeof("termen:")-1;
    }
    size_t offset=strlen(prefix);
    char local[512],*line=local;
    va_list copy;
    va_copy(copy,args);
    int size=vsnprintf(local+offset,sizeof local-offset,format,copy);
    va_end(copy);
    if (size>=0 && offset+(size_t)size>=sizeof local) {
        line=malloc(offset+(size_t)size+1);
        if (line) vsnprintf(line+offset,(size_t)size+1,format,args);
    }
    if (line && size>=0) {
        size_t n=offset+(size_t)size;
        memcpy(line,prefix,offset);
#ifdef _WIN32
        // Only runtime logs may be queued and dropped under backpressure.
        if (!receiver && redirected) app_log_pipe_record(line,n);
        else
#endif
            app_diagnostic(line,n);
    }
    if (line!=local) free(line);
    va_end(args);
}

void app_diagnostic(const char *line,size_t n)
{
    if (receiver) receiver(target,line,n);
#ifdef _WIN32
    else if (console) {
        CONSOLE_SCREEN_BUFFER_INFO screen;
        DWORD written;
        if (GetConsoleScreenBufferInfo(console,&screen) && screen.dwCursorPosition.X)
            WriteConsoleW(console,L"\r\n",2,&written,NULL);
        bool newline=n && line[n-1]=='\n';
        if (newline) --n;
        if (n && n<=INT_MAX) {
            wchar_t *text=malloc(n*sizeof *text);
            int count=text ? MultiByteToWideChar(CP_UTF8,0,line,(int)n,text,(int)n) : 0;
            if (count) WriteConsoleW(console,text,count,&written,NULL);
            free(text);
        }
        if (newline) WriteConsoleW(console,L"\r\n",2,&written,NULL);
    }
#endif
    else fwrite(line,1,n,stderr);
}
