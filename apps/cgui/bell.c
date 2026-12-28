#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include "common/diagnostic.h"
#include "terminal_spawn.h"
#include "notice_command.h"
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

bool gui_spawn_streams(const char *command,HANDLE input,HANDLE output,HANDLE err,HANDLE job,HANDLE *child,const startup_config *cfg,const wchar_t *cwd)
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
    bool custom=cfg && cfg->child_env_count;
    wchar_t *env=custom ? child_environment(cfg) : NULL;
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
                               env,cwd,&startup.StartupInfo,&process)) {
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

bool gui_spawn_hidden(const char *command,HANDLE input,HANDLE *child,const startup_config *cfg,const wchar_t *cwd)
{
    return gui_spawn_streams(command,input,NULL,NULL,NULL,child,cfg,cwd);
}

static bool launch(bell_state *state,const char *command)
{
    (void)state;
    return gui_spawn_hidden(command,NULL,NULL,NULL,NULL);
}

static void reap_launchers(bell_state *state,bool closing)
{
    struct bell_child **slot=&state->children;
    while (*slot) {
        struct bell_child *child=*slot;
        DWORD wait=WaitForSingleObject(child->process,0),code;
        if (wait==WAIT_TIMEOUT && !closing) {
            slot=&child->next;
            continue;
        }
        if (wait==WAIT_OBJECT_0 && GetExitCodeProcess(child->process,&code) && code)
            app_log(APP_WARNING,"termole: pipe process exited (%lu)\n",(unsigned long)code);
        *slot=child->next;
        CloseHandle(child->process);
        free(child);
    }
}

void bell_reap(bell_state *state) { reap_launchers(state,false); }
void bell_close(bell_state *state)
{
    pipe_jobs_reap(&state->pipes,true);
    // A browser may outlive the terminal. Only release the tracking handle.
    reap_launchers(state,true);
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
#define BELL_ENV (*_NSGetEnviron())
#else
extern char **environ;
#define BELL_ENV environ
#endif

struct bell_child {
    pid_t pid;
    bool report_exit;
    struct bell_child *next;
};

void bell_reap(bell_state *state)
{
    struct bell_child **slot=&state->children;
    while (*slot) {
        struct bell_child *child=*slot;
        int status=0;
        pid_t result=waitpid(child->pid,&status,WNOHANG);
        if (result==child->pid && child->report_exit && WIFEXITED(status) && WEXITSTATUS(status))
            app_log(APP_WARNING,"termole: pipe process exited (%d)\n",WEXITSTATUS(status));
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

bool gui_spawn_streams(pid_t *pid,const char *program,char *const *args,int input,int output,int err,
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
    if (!error && cfg && cfg->child_env_count && !(env=child_environment(cfg))) error=ENOMEM;
    if (!error) error=posix_spawnp(pid,program,&actions,&attributes,args,env ? env : BELL_ENV);
    free(env);
    posix_spawnattr_destroy(&attributes);
    posix_spawn_file_actions_destroy(&actions);
    return !error;
}

bool gui_spawn_redirected(pid_t *pid,const char *program,char *const *args,int input,
                          const startup_config *cfg,const char *cwd)
{
    return gui_spawn_streams(pid,program,args,input,-1,-1,cfg,cwd);
}

bool gui_spawn_process(bell_state *state,const char *program,char *const *args)
{
    struct bell_child *child=calloc(1,sizeof *child);
    if (!child) return false;
    if (!gui_spawn_redirected(&child->pid,program,args,-1,NULL,NULL)) { free(child); return false; }
    child->next=state->children;
    state->children=child;
    return true;
}

bool gui_spawn_launcher(bell_state *state,const char *program,char *const *args)
{
    if (!gui_spawn_process(state,program,args)) return false;
    state->children->report_exit=true;
    return true;
}

static bool launch(bell_state *state,const char *command)
{
    char *args[]={"sh","-c",(char *)command,NULL};
    return gui_spawn_process(state,"/bin/sh",args);
}
#endif

bool notice_same_backend(const startup_config *a,const startup_config *b)
{
    if (!a->notice_command[0]) return !b->notice_command[0];
    if (strcmp(a->notice_command,b->notice_command) || strcmp(a->notice_action,b->notice_action) ||
        strcmp(a->notice_close,b->notice_close) || a->has_directory!=b->has_directory ||
        a->child_env_count!=b->child_env_count) return false;
#ifdef _WIN32
    if (a->has_directory && wcscmp(a->directory,b->directory)) return false;
#else
    if (a->has_directory && strcmp(a->directory,b->directory)) return false;
#endif
    const char *p=a->child_env;
    for (size_t i=0;i<a->child_env_count;++i,p+=strlen(p)+1) {
        const char *q=b->child_env;
        size_t j=0;
        for (;j<b->child_env_count;++j,q+=strlen(q)+1)
            if (!strcmp(p,q)) break;
        if (j==b->child_env_count) return false;
    }
    return true;
}

bool notice_start(notice_helper *h,const startup_config *cfg,const termole_notification *m,
                  const char *window,const char *icon,uint32_t replace)
{
    launch_command cmd;
    if (h->active || !notice_expand(&cmd,cfg,m,window,icon,replace,false)) return false;
    const config_char *cwd=cfg->has_directory ? cfg->directory : NULL;
    *h=(notice_helper){0};
#ifdef _WIN32
    SECURITY_ATTRIBUTES sa={sizeof sa,NULL,TRUE};
    HANDLE writer;
    if (CreatePipe(&h->reader,&writer,&sa,0)) {
        h->active=SetHandleInformation(h->reader,HANDLE_FLAG_INHERIT,0) &&
            gui_spawn_streams(cmd.line,NULL,writer,NULL,NULL,&h->process,cfg,cwd);
        CloseHandle(writer);
        if (!h->active) CloseHandle(h->reader);
    }
#else
    int fd[2];
    if (!pipe(fd)) {
        if (fcntl(fd[0],F_SETFD,FD_CLOEXEC)==0 && fcntl(fd[1],F_SETFD,FD_CLOEXEC)==0 &&
            fcntl(fd[0],F_SETFL,O_NONBLOCK)==0 &&
            gui_spawn_streams(&h->process,cmd.argv[0],cmd.argv,-1,fd[1],-1,cfg,cwd)) {
            h->reader=fd[0];
            h->active=true;
        } else close(fd[0]);
        close(fd[1]);
    }
#endif
    launch_free(&cmd);
    if (!h->active) app_log(APP_WARNING,"termole: cannot start notification command\n");
    return h->active;
}

void notice_stop(notice_helper *h,bell_state *children,const startup_config *cfg,bool close_remote)
{
    if (!h->active) return;
#ifdef _WIN32
    (void)children;
    if (h->process) {
        if (WaitForSingleObject(h->process,0)==WAIT_TIMEOUT) TerminateProcess(h->process,1);
        CloseHandle(h->process);
        CloseHandle(h->reader);
    }
#else
    if (h->process>0) {
        close(h->reader);
        kill(h->process,SIGKILL);
        while (waitpid(h->process,NULL,0)<0 && errno==EINTR) {}
    }
#endif
    uint32_t id=h->reply.id;
    bool send=close_remote && h->reply.has_id && cfg->notice_close[0];
    *h=(notice_helper){0};
    if (!send) return;
    launch_command cmd;
    termole_notification empty={0};
    if (!notice_expand(&cmd,cfg,&empty,"","",id,true)) return;
    const config_char *cwd=cfg->has_directory ? cfg->directory : NULL;
#ifdef _WIN32
    gui_spawn_hidden(cmd.line,NULL,NULL,cfg,cwd);
#else
    struct bell_child *child=calloc(1,sizeof *child);
    if (child && gui_spawn_redirected(&child->pid,cmd.argv[0],cmd.argv,-1,cfg,cwd)) {
        child->next=children->children;
        children->children=child;
    } else free(child);
#endif
    launch_free(&cmd);
}

int notice_poll(notice_helper *h,unsigned buttons)
{
    if (!h->active || !h->process) return -1;
    /* Bound work per UI turn even for a helper that never stops writing. */
    for (int i=0;i<16;++i) {
        char data[4096];
#ifdef _WIN32
        DWORD available=0,n=0;
        DWORD status=WaitForSingleObject(h->process,0);
        if (!PeekNamedPipe(h->reader,NULL,0,NULL,&available,NULL) && GetLastError()!=ERROR_BROKEN_PIPE) return -2;
        if (available) {
            if (!ReadFile(h->reader,data,available<sizeof data ? available : sizeof data,&n,NULL)) return -2;
        } else {
            if (status==WAIT_TIMEOUT) return -1;
            DWORD code;
            if (status!=WAIT_OBJECT_0 || !GetExitCodeProcess(h->process,&code) || code) return -2;
            CloseHandle(h->reader);
            CloseHandle(h->process);
            h->process=NULL;
        }
#else
        ssize_t n=read(h->reader,data,sizeof data);
        if (n<0 && (errno==EAGAIN || errno==EINTR)) return -1;
        if (n<0) return -2;
        if (!n) {
            int status;
            pid_t pid=waitpid(h->process,&status,WNOHANG);
            if (!pid || (pid<0 && errno==EINTR)) return -1;
            close(h->reader);
            h->process=0;
            if (pid<0 || !WIFEXITED(status) || WEXITSTATUS(status)) return -2;
        }
#endif
        int action=notice_feed(&h->reply,data,(size_t)n,!n,buttons);
        if (action>=0) return action;
        if (!n) return h->reply.has_id ? -1 : -2;
    }
    return -1;
}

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
