#include "common/diagnostic.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

static _Thread_local app_log_level threshold=APP_WARNING;
static _Thread_local app_log_sink receiver;
static _Thread_local void *target;

void app_log_route(app_log_sink sink,void *context)
{
    receiver=sink;
    target=context;
}

void app_log_threshold(app_log_level level) { threshold=level; }

void app_log(app_log_level level,const char *format,...)
{
    if (level>threshold) return;
    va_list args;
    va_start(args,format);
    if (!receiver) {
        vfprintf(stderr,format,args);
    } else {
        char local[512];
        va_list copy;
        va_copy(copy,args);
        int size=vsnprintf(local,sizeof local,format,copy);
        va_end(copy);
        if (size>=0 && (size_t)size<sizeof local) receiver(target,local,(size_t)size);
        else if (size>0) {
            char *line=malloc((size_t)size+1);
            if (line) {
                vsnprintf(line,(size_t)size+1,format,args);
                receiver(target,line,(size_t)size);
                free(line);
            }
        }
    }
    va_end(args);
}
