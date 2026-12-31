#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include "common/diagnostic.h"
#include "terminal_spawn.h"
#include "pipe_job.h"
#include "notice_command.h"
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>

static bool launch(bell_state *state,const char *command)
{
    (void)state;
    return gui_spawn_hidden(command,NULL,NULL,NULL);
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
            app_log(APP_WARNING,"termen: pipe process exited (%lu)\n",(unsigned long)code);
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
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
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
            app_log(APP_WARNING,"termen: pipe process exited (%d)\n",WEXITSTATUS(status));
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

bool gui_spawn_process(bell_state *state,const char *program,char *const *args)
{
    struct bell_child *child=calloc(1,sizeof *child);
    if (!child) return false;
    if (!gui_spawn_redirected(&child->pid,program,args,-1,NULL)) { free(child); return false; }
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
    child_context child_cfg=child_settings(cfg);
    *h=(notice_helper){0};
#ifdef _WIN32
    SECURITY_ATTRIBUTES sa={sizeof sa,NULL,TRUE};
    HANDLE writer;
    if (CreatePipe(&h->reader,&writer,&sa,0)) {
        h->active=SetHandleInformation(h->reader,HANDLE_FLAG_INHERIT,0) &&
            gui_spawn_streams(cmd.line,NULL,writer,NULL,NULL,&h->process,&child_cfg);
        CloseHandle(writer);
        if (!h->active) CloseHandle(h->reader);
    }
#else
    int fd[2];
    if (!pipe(fd)) {
        if (fcntl(fd[0],F_SETFD,FD_CLOEXEC)==0 && fcntl(fd[1],F_SETFD,FD_CLOEXEC)==0 &&
            fcntl(fd[0],F_SETFL,O_NONBLOCK)==0 &&
            gui_spawn_streams(&h->process,cmd.argv[0],cmd.argv,-1,fd[1],-1,&child_cfg)) {
            h->reader=fd[0];
            h->active=true;
        } else close(fd[0]);
        close(fd[1]);
    }
#endif
    launch_free(&cmd);
    if (!h->active) app_log(APP_WARNING,"termen: cannot start notification command\n");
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
    child_context child_cfg=child_settings(cfg);
#ifdef _WIN32
    gui_spawn_hidden(cmd.line,NULL,NULL,&child_cfg);
#else
    struct bell_child *child=calloc(1,sizeof *child);
    if (child && gui_spawn_redirected(&child->pid,cmd.argv[0],cmd.argv,-1,&child_cfg)) {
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
        app_log(APP_WARNING,"termen: failed to launch bell.command\n");
}
