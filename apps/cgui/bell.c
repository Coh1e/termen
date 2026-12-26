#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include "common/diagnostic.h"
#include "terminal_spawn.h"
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>

static int env_order(const void *a,const void *b)
{
    const wchar_t *x=*(const wchar_t *const *)a,*y=*(const wchar_t *const *)b;
    /* Preserve drive-local entries such as =C:=C:\\dir. */
    int nx=1+(int)wcscspn(x+1,L"="),ny=1+(int)wcscspn(y+1,L"=");
    return CompareStringOrdinal(x,nx,y,ny,TRUE)-CSTR_EQUAL;
}

static wchar_t *child_environment(const startup_config *cfg)
{
    wchar_t *base=GetEnvironmentStringsW(),*block=NULL;
    if (!base) return NULL;
    size_t count=0;
    const wchar_t *end=base;
    while (*end) { ++count; end+=wcslen(end)+1; }
    const wchar_t **entries=malloc((count+cfg->child_env_count)*sizeof *entries);
    wchar_t overrides[8192];
    if (entries && MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,cfg->child_env,
                                      (int)cfg->child_env_used,overrides,8192)) {
        size_t n=0;
        for (const wchar_t *p=base;*p;p+=wcslen(p)+1) entries[n++]=p;
        const wchar_t *item=overrides;
        for (size_t i=0;i<cfg->child_env_count;i++,item+=wcslen(item)+1) {
            size_t j=0;
            while (j<n && env_order(&entries[j],&item)) ++j;
            entries[j]=item;
            if (j==n) ++n;
        }
        qsort(entries,n,sizeof *entries,env_order);
        block=malloc(((size_t)(end-base)+cfg->child_env_used+1)*sizeof *block);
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

bool gui_spawn_hidden(const char *command,HANDLE input,HANDLE *child,const startup_config *cfg,const wchar_t *cwd)
{
    wchar_t line[4096];
    if (!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,command,-1,line,4096)) return false;
    STARTUPINFOEXW startup={0};
    startup.StartupInfo.cb=sizeof startup;
    startup.StartupInfo.dwFlags=STARTF_USESTDHANDLES;
    SIZE_T size=0;
    InitializeProcThreadAttributeList(NULL,1,0,&size);
    if (!size) return false;
    startup.lpAttributeList=malloc(size);
    if (!startup.lpAttributeList) return false;
    bool ok=false;
    bool custom=cfg && cfg->child_env_count;
    wchar_t *env=custom ? child_environment(cfg) : NULL;
    if (custom && !env) { free(startup.lpAttributeList); return false; }
    if (InitializeProcThreadAttributeList(startup.lpAttributeList,1,0,&size)) {
        SECURITY_ATTRIBUTES security={sizeof security,NULL,TRUE};
        HANDLE nul=CreateFileW(L"NUL",GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,
                               &security,OPEN_EXISTING,0,NULL);
        if (nul!=INVALID_HANDLE_VALUE) {
            HANDLE handles[]={nul,input};
            startup.StartupInfo.hStdInput=input ? input : nul;
            startup.StartupInfo.hStdOutput=nul;
            startup.StartupInfo.hStdError=nul;
            PROCESS_INFORMATION process={0};
            if (UpdateProcThreadAttribute(startup.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                          handles,input ? sizeof handles : sizeof nul,NULL,NULL) &&
                CreateProcessW(NULL,line,NULL,NULL,TRUE,CREATE_NO_WINDOW|EXTENDED_STARTUPINFO_PRESENT|CREATE_UNICODE_ENVIRONMENT,
                               env,cwd,&startup.StartupInfo,&process)) {
                CloseHandle(process.hThread);
                if (child) *child=process.hProcess;
                else CloseHandle(process.hProcess);
                ok=true;
            }
            CloseHandle(nul);
        }
        DeleteProcThreadAttributeList(startup.lpAttributeList);
    }
    free(env);
    free(startup.lpAttributeList);
    return ok;
}

static bool launch(bell_state *state,const char *command)
{
    (void)state;
    return gui_spawn_hidden(command,NULL,NULL,NULL,NULL);
}

void bell_reap(bell_state *state) { (void)state; }
void bell_close(bell_state *state) { pipe_jobs_reap(&state->pipes,true); }
#else
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <crt_externs.h>
#define BELL_ENV (*_NSGetEnviron())
#else
extern char **environ;
#define BELL_ENV environ
#endif

struct bell_child {
    pid_t pid;
    struct bell_child *next;
};

void bell_reap(bell_state *state)
{
    struct bell_child **slot=&state->children;
    while (*slot) {
        struct bell_child *child=*slot;
        pid_t result=waitpid(child->pid,NULL,WNOHANG);
        if (result==child->pid || (result<0 && errno==ECHILD)) {
            *slot=child->next;
            free(child);
        } else slot=&child->next;
    }
}

void bell_close(bell_state *state)
{
    pipe_jobs_reap(&state->pipes,true);
    // The standalone GUI is exiting. Leave running user commands independent.
    bell_reap(state);
    while (state->children) {
        struct bell_child *child=state->children;
        state->children=child->next;
        free(child);
    }
}

static char **child_environment(const startup_config *cfg)
{
    size_t n=0;
    char **base=BELL_ENV;
    while (base[n]) ++n;
    char **entries=malloc((n+cfg->child_env_count+1)*sizeof *entries);
    if (!entries) return NULL;
    memcpy(entries,base,n*sizeof *entries);
    const char *item=cfg->child_env;
    for (size_t i=0;i<cfg->child_env_count;i++,item+=strlen(item)+1) {
        size_t len=strcspn(item,"=")+1,j=0;
        while (j<n && strncmp(entries[j],item,len)) ++j;
        entries[j]=(char *)item;
        if (j==n) ++n;
    }
    entries[n]=NULL;
    return entries;
}

bool gui_spawn_redirected(pid_t *pid,const char *program,char *const *args,int input,
                          const startup_config *cfg,const char *cwd)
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
    if (cwd) error=posix_spawn_file_actions_addchdir_np(&actions,cwd);
    if (!error && input>=0) error=posix_spawn_file_actions_adddup2(&actions,input,0);
    for (int fd=input>=0 ? 1 : 0;fd<3 && !error;++fd)
        error=posix_spawn_file_actions_addopen(&actions,fd,"/dev/null",fd ? O_WRONLY : O_RDONLY,0);
#ifdef __APPLE__
    if (!error) error=posix_spawnattr_setflags(&attributes,POSIX_SPAWN_CLOEXEC_DEFAULT);
#elif defined(__GLIBC__)
#if __GLIBC_PREREQ(2,34)
    if (!error) error=posix_spawn_file_actions_addclosefrom_np(&actions,3);
#endif
#endif
    char **env=NULL;
    if (!error && cfg && cfg->child_env_count && !(env=child_environment(cfg))) error=ENOMEM;
    if (!error) error=posix_spawnp(pid,program,&actions,&attributes,args,env ? env : BELL_ENV);
    free(env);
    posix_spawnattr_destroy(&attributes);
    posix_spawn_file_actions_destroy(&actions);
    return !error;
}

bool gui_spawn_process(bell_state *state,const char *program,char *const *args)
{
    struct bell_child *child=malloc(sizeof *child);
    if (!child) return false;
    if (!gui_spawn_redirected(&child->pid,program,args,-1,NULL,NULL)) { free(child); return false; }
    child->next=state->children;
    state->children=child;
    return true;
}

static bool launch(bell_state *state,const char *command)
{
    char *args[]={"sh","-c",(char *)command,NULL};
    return gui_spawn_process(state,"/bin/sh",args);
}
#endif

// Filter a drained batch for the window. An explicit OSC request takes
// precedence over the synthetic bell notice, even when it is suppressed.
int bell_filter(bell_state *state,const startup_config *cfg,termole_shell_batch *batch,
                 unsigned effects,bool focused,bool visible,uint64_t now)
{
    if (!batch->notification_count && (effects&BELL_NOTIFY)) {
        batch->notifications[0]=(termole_notification){.body="Terminal bell",.focus=1,.urgency=1,.timeout_ms=-1};
        batch->notification_count=1;
        batch->script_start=batch->script_ring ? 0 : 1;
    }
    unsigned start=batch->script_start;
    batch->script_start=batch->notification_count;
    if (cfg->disable_notifications || now<state->next_notification) return -1;
    for (unsigned i=0;i<batch->notification_count;++i) {
        if (!termole_notification_allowed(&batch->notifications[i],!cfg->allow_focused_notifications,
                                          focused,visible)) continue;
        state->next_notification=now+1000;
        batch->notification_count=(uint8_t)(i+1);
        batch->script_start=(uint8_t)(i<start ? i+1 : i);
        return (int)i;
    }
    return -1;
}

void bell_dispatch(bell_state *state,const startup_config *cfg,unsigned effects)
{
    bell_reap(state);
    pipe_jobs_reap(&state->pipes,false);
    if ((effects&BELL_COMMAND) && !launch(state,cfg->bell_command))
        app_log(APP_WARNING,"termole: failed to launch bell.command\n");
}
