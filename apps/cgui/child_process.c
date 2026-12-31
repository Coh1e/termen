#ifndef _WIN32
#define _GNU_SOURCE
#elif !defined(_WIN32_WINNT)
#define _WIN32_WINNT 0x0A00
#endif
#include "child_process.h"
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <wchar.h>

static int env_order(const void *a,const void *b)
{
    const wchar_t *x=*(const wchar_t *const *)a,*y=*(const wchar_t *const *)b;
    /* Preserve drive-local entries such as =C:=C:\\dir. */
    int nx=1+(int)wcscspn(x+1,L"="),ny=1+(int)wcscspn(y+1,L"=");
    return CompareStringOrdinal(x,nx,y,ny,TRUE)-CSTR_EQUAL;
}

static wchar_t *environment(const child_context *cfg)
{
    wchar_t *base=GetEnvironmentStringsW(),*block=NULL;
    if (!base) return NULL;
    size_t count=0;
    const wchar_t *end=base;
    while (*end) { ++count; end+=wcslen(end)+1; }
    const wchar_t **entries=malloc((count+cfg->count)*sizeof *entries);
    wchar_t overrides[8192];
    if (entries && MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,cfg->env,
                                      (int)cfg->used,overrides,8192)) {
        size_t n=0;
        for (const wchar_t *p=base;*p;p+=wcslen(p)+1) entries[n++]=p;
        const wchar_t *item=overrides;
        for (size_t i=0;i<cfg->count;i++,item+=wcslen(item)+1) {
            size_t j=0;
            while (j<n && env_order(&entries[j],&item)) ++j;
            entries[j]=item;
            if (j==n) ++n;
        }
        qsort(entries,n,sizeof *entries,env_order);
        block=malloc(((size_t)(end-base)+cfg->used+1)*sizeof *block);
        if (block) {
            wchar_t *out=block;
            for (size_t i=0;i<n;i++) {
                size_t len=wcslen(entries[i])+1;
                wmemcpy(out,entries[i],len);
                out+=len;
            }
            *out=0;
        }
    }
    free(entries);
    FreeEnvironmentStringsW(base);
    return block;
}

bool gui_spawn_streams(const char *command,HANDLE input,HANDLE output,HANDLE err,HANDLE job,HANDLE *child,const child_context *cfg)
{
    wchar_t line[32767];
    if (!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,command,-1,line,32767)) return false;
    STARTUPINFOEXW startup={0};
    startup.StartupInfo.cb=sizeof startup;
    startup.StartupInfo.dwFlags=STARTF_USESTDHANDLES;
    SIZE_T size=0;
    InitializeProcThreadAttributeList(NULL,1,0,&size);
    if (!size) return false;
    startup.lpAttributeList=malloc(size);
    if (!startup.lpAttributeList) return false;
    bool ok=false;
    bool custom=cfg && cfg->count;
    wchar_t *env=custom ? environment(cfg) : NULL;
    if (custom && !env) { free(startup.lpAttributeList); return false; }
    if (InitializeProcThreadAttributeList(startup.lpAttributeList,1,0,&size)) {
        SECURITY_ATTRIBUTES security={sizeof security,NULL,TRUE};
        HANDLE nul=CreateFileW(L"NUL",GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,
                               &security,OPEN_EXISTING,0,NULL);
        if (nul!=INVALID_HANDLE_VALUE) {
            HANDLE handles[]={job ? input : nul,job ? output : input ? input : output,err};
            startup.StartupInfo.hStdInput=input ? input : nul;
            startup.StartupInfo.hStdOutput=output ? output : nul;
            startup.StartupInfo.hStdError=err ? err : nul;
            PROCESS_INFORMATION process={0};
            if (UpdateProcThreadAttribute(startup.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                          handles,job ? sizeof handles : (input || output) ? 2*sizeof nul : sizeof nul,NULL,NULL) &&
                CreateProcessW(NULL,line,NULL,NULL,TRUE,(job ? CREATE_SUSPENDED : 0)|CREATE_NO_WINDOW|EXTENDED_STARTUPINFO_PRESENT|CREATE_UNICODE_ENVIRONMENT,
                               env,cfg ? cfg->directory : NULL,&startup.StartupInfo,&process)) {
                ok=!job || (AssignProcessToJobObject(job,process.hProcess) && ResumeThread(process.hThread)!=MAXDWORD);
                if (!ok) TerminateProcess(process.hProcess,1);
                CloseHandle(process.hThread);
                if (!ok || !child) CloseHandle(process.hProcess);
                else *child=process.hProcess;
            }
            CloseHandle(nul);
        }
        DeleteProcThreadAttributeList(startup.lpAttributeList);
    }
    free(env);
    free(startup.lpAttributeList);
    return ok;
}

bool gui_spawn_hidden(const char *command,HANDLE input,HANDLE *child,const child_context *cfg)
{
    return gui_spawn_streams(command,input,NULL,NULL,NULL,child,cfg);
}

#else
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <crt_externs.h>
#define CHILD_ENV (*_NSGetEnviron())
#else
extern char **environ;
#define CHILD_ENV environ
#endif

static char **environment(const child_context *cfg)
{
    size_t n=0;
    char **base=CHILD_ENV;
    while (base[n]) ++n;
    char **entries=malloc((n+cfg->count+1)*sizeof *entries);
    if (!entries) return NULL;
    memcpy(entries,base,n*sizeof *entries);
    const char *item=cfg->env;
    for (size_t i=0;i<cfg->count;i++,item+=strlen(item)+1) {
        size_t len=strcspn(item,"=")+1,j=0;
        while (j<n && strncmp(entries[j],item,len)) ++j;
        entries[j]=(char *)item;
        if (j==n) ++n;
    }
    entries[n]=NULL;
    return entries;
}

bool gui_spawn_streams(pid_t *pid,const char *program,char *const *args,int input,int output,int err,
                          const child_context *cfg)
{
    posix_spawn_file_actions_t actions;
    posix_spawnattr_t attributes;
    int error=posix_spawn_file_actions_init(&actions);
    if (error) return false;
    error=posix_spawnattr_init(&attributes);
    if (error) {
        posix_spawn_file_actions_destroy(&actions);
        return false;
    }
    if (cfg && cfg->directory) error=posix_spawn_file_actions_addchdir_np(&actions,cfg->directory);
    if (!error && input>=0) error=posix_spawn_file_actions_adddup2(&actions,input,0);
    if (!error && output>=0) error=posix_spawn_file_actions_adddup2(&actions,output,1);
    if (!error && err>=0) error=posix_spawn_file_actions_adddup2(&actions,err,2);
    if (!error && err>=0) error=posix_spawnattr_setpgroup(&attributes,0);
    short flags=err>=0 ? POSIX_SPAWN_SETPGROUP : 0;
    for (int fd=input>=0 ? 1 : 0;fd<3 && !error;++fd)
        if ((fd!=1 || output<0) && (fd!=2 || err<0)) error=posix_spawn_file_actions_addopen(&actions,fd,"/dev/null",fd ? O_WRONLY : O_RDONLY,0);
#ifdef __APPLE__
    flags|=POSIX_SPAWN_CLOEXEC_DEFAULT;
#elif defined(__GLIBC__)
#if __GLIBC_PREREQ(2,34)
    if (!error) error=posix_spawn_file_actions_addclosefrom_np(&actions,3);
#endif
#endif
    if (!error) error=posix_spawnattr_setflags(&attributes,flags);
    char **env=NULL;
    if (!error && cfg && cfg->count && !(env=environment(cfg))) error=ENOMEM;
    if (!error) error=posix_spawnp(pid,program,&actions,&attributes,args,env ? env : CHILD_ENV);
    free(env);
    posix_spawnattr_destroy(&attributes);
    posix_spawn_file_actions_destroy(&actions);
    return !error;
}

bool gui_spawn_redirected(pid_t *pid,const char *program,char *const *args,int input,
                          const child_context *cfg)
{
    return gui_spawn_streams(pid,program,args,input,-1,-1,cfg);
}

#endif
