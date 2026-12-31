#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "terminal_spawn.h"
#include "pipe_job.h"
#include "spawn_args.h"
#include "core/unicode.h"
#include <string.h>
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#define equal_prefix _strnicmp
#else
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#define equal_prefix strncasecmp
#endif

char *stream_command(const char *command,bool diagnostic,bool hosted)
{
    if (!command[strspn(command," \t")] || strlen(command)>32767*3) return NULL;
    char client[48]="";
#ifdef _WIN32
    wchar_t wide[32768];
    DWORD n=GetModuleFileNameW(NULL,wide,ARRAYSIZE(wide));
    if (!n || n>=ARRAYSIZE(wide)) return NULL;
    int bytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide,-1,NULL,0,NULL,NULL);
    char *exe=bytes ? malloc(bytes) : NULL;
    if (!exe || !WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide,-1,exe,bytes,NULL,NULL)) {
        free(exe);
        return NULL;
    }
    unsigned long pid=GetCurrentProcessId();
#else
#ifdef __APPLE__
    char exe[4096];
    uint32_t length=sizeof exe;
    if (_NSGetExecutablePath(exe,&length)) return NULL;
#else
    const char *exe="/proc/self/exe";
#endif
    unsigned long pid=(unsigned long)getpid();
#endif
    if (hosted) snprintf(client,sizeof client,"--client %lu ",pid);
    size_t cap=strlen(exe)+strlen(command)+96;
    char *line=malloc(cap);
    if (line) snprintf(line,cap,"\"%s\" %s--pipe %s-e %s",exe,client,diagnostic ? "--stderr " : "",command);
#ifdef _WIN32
    free(exe);
#endif
    return line;
}

static int hex_digit(unsigned char c)
{
    if (c>='0' && c<='9') return c-'0';
    if (c>='a' && c<='f') return c-'a'+10;
    if (c>='A' && c<='F') return c-'A'+10;
    return -1;
}

bool local_directory(const char *uri,const char *host,config_char *path,size_t capacity)
{
    if (!uri || !capacity || equal_prefix(uri,"file://",7)) return false;
    const char *authority=uri+7,*p=strchr(authority,'/');
    if (!p) return false;
    size_t len=(size_t)(p-authority);
    if (len && !(len==9 && !equal_prefix(authority,"localhost",9)) &&
        !(host && len==strlen(host) && !equal_prefix(authority,host,len))) return false;
#ifdef _WIN32
    ++p;
#endif
    char decoded[TERMOLE_DIRECTORY_URI_CAPACITY];
    size_t n=0;
    while (*p) {
        unsigned char c=(unsigned char)*p++;
        if (c=='?' || c=='#' || n+1>=sizeof decoded) return false;
        if (c=='%') {
            if (!p[0] || !p[1]) return false;
            int hi=hex_digit(p[0]),lo=hex_digit(p[1]);
            if (hi<0 || lo<0) return false;
            c=(unsigned char)(hi*16+lo);
            p+=2;
        }
        if (c<32 || c==127) return false;
#ifdef _WIN32
        if (c=='"' || (c==':' && n!=1)) return false;
        if (c=='/') c='\\';
#endif
        decoded[n++]=(char)c;
    }
    decoded[n]=0;
    termole_utf8_decoder state={0};
    const char *bytes=decoded;
    size_t left=n;
    uint32_t cp;
    while (left) {
        if (!termole_utf8_next(&state,&bytes,&left,&cp) || cp==0xfffd) return false;
    }
#ifdef _WIN32
    if (n<3 || decoded[1]!=':' || decoded[2]!='\\' ||
        !((decoded[0]>='A' && decoded[0]<='Z') || (decoded[0]>='a' && decoded[0]<='z'))) return false;
    return MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,decoded,-1,path,(int)capacity)>0;
#else
    if (!n || decoded[0]!='/' || decoded[1]=='/' || n>=capacity) return false;
    memcpy(path,decoded,n+1);
    return true;
#endif
}

const config_char *receiver_directory(const startup_config *cfg,const char *uri,config_char path[4096])
{
    char host[256]={0};
#ifdef _WIN32
    DWORD length=sizeof host;
    if (!GetComputerNameA(host,&length)) host[0]=0;
    if (local_directory(uri,host,path,4096)) {
        DWORD attributes=GetFileAttributesW(path);
        if (attributes!=INVALID_FILE_ATTRIBUTES && (attributes&FILE_ATTRIBUTE_DIRECTORY)) return path;
    }
#else
    if (gethostname(host,sizeof host-1)) host[0]=0;
    struct stat st;
    if (local_directory(uri,host,path,4096) && !stat(path,&st) &&
        S_ISDIR(st.st_mode) && !access(path,X_OK)) return path;
#endif
    return cfg->has_directory ? cfg->directory : NULL;
}

void send_snapshot(pipe_job **jobs,const char *command,const char *data,size_t size,
                   const startup_config *cfg,const char *uri)
{
    config_char path[4096];
    child_context child=child_settings(cfg);
    child.directory=receiver_directory(cfg,uri,path);
    pipe_jobs_send(jobs,command,data,size,&child);
}
bool spawn_terminal(bell_state *children,const startup_config *cfg,const char *uri,
                    const config_char *config,const config_char *script,const config_char *grid,bool grid_pixels,initial_window_mode mode,
                    bool (*hosted)(int,const config_char **),const char *command)
{
    config_char path[4096],shell[sizeof cfg->shell+6];
    if (command && *command) {
#ifdef _WIN32
        wcscpy(shell,L"shell=");
        if (!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,command,-1,shell+6,sizeof cfg->shell)) return false;
#else
        if (strlen(command)>=sizeof cfg->shell) return false;
        strcpy(shell,"shell=");
        strcat(shell,command);
#endif
    } else command=NULL;
    const config_char *directory=receiver_directory(cfg,uri,path);
    const spawn_settings settings={
        .config=config,.script=script,.directory=directory,.grid=grid,.shell=command ? shell : NULL,
        .overrides=cfg->overrides,.count=cfg->override_count,.pixels=grid_pixels,
        .maximized=mode==START_MAXIMIZED,.fullscreen=mode==START_FULLSCREEN
    };
    return launch_terminal(&settings,hosted,children);
}

#ifndef _WIN32
bool launch_local_terminal(void *children,char **args)
{
#ifdef __APPLE__
    char exe[4096];
    uint32_t length=sizeof exe;
    if (_NSGetExecutablePath(exe,&length)) return false;
#else
    const char *exe="/proc/self/exe";
#endif
    return gui_spawn_process(children,exe,args);
}
#endif
