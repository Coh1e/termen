#include "platform/posix_pty.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

static int reap(PosixPty pty)
{
    int status;
    int ok = waitpid(pty.child, &status, 0) == pty.child && WIFEXITED(status) &&
             WEXITSTATUS(status) == 0;
    close(pty.master);
    return ok;
}

#ifdef __linux__
#include <poll.h>
#include <pthread.h>

/* Stop the pipe session between opening its PTY and forking. A second
   session must not hold its slave open while waiting for user input. */
static pthread_mutex_t gate=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed=PTHREAD_COND_INITIALIZER;
static _Thread_local int pause_fork;
static int opened,resume;
static PosixPty short_lived;

static void before_fork(void)
{
    if (!pause_fork) return;
    pthread_mutex_lock(&gate);
    opened=1;
    pthread_cond_broadcast(&changed);
    while (!resume) pthread_cond_wait(&changed,&gate);
    pthread_mutex_unlock(&gate);
}

static void *start_short(void *unused)
{
    (void)unused;
    char *args[]={"/bin/sh","-c","exit 37",NULL};
    PosixPtyOptions options={.argv=args,.columns=80,.rows=24,.confirm_exec=true,.pipe_io=true};
    pause_fork=1;
    if (!spawn_posix_pty(&options,&short_lived)) {
        pthread_mutex_lock(&gate);
        opened=-1;
        pthread_cond_broadcast(&changed);
        pthread_mutex_unlock(&gate);
    }
    return NULL;
}

static int overlap(void)
{
    pthread_t worker;
    if (pthread_atfork(before_fork,NULL,NULL) || pthread_create(&worker,NULL,start_short,NULL)) return 15;
    pthread_mutex_lock(&gate);
    while (!opened) pthread_cond_wait(&changed,&gate);
    pthread_mutex_unlock(&gate);

    char *args[]={"/bin/sh","-c","read -r line && test \"$line\" = finish",NULL};
    PosixPtyOptions options={.argv=args,.columns=80,.rows=24,.confirm_exec=true};
    PosixPty peer;
    int live=spawn_posix_pty(&options,&peer);
    pthread_mutex_lock(&gate);
    resume=1;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&gate);
    pthread_join(worker,NULL);
    int rc=0,status;
    if (opened!=1) rc=16;
    else {
        if (waitpid(short_lived.child,&status,0)!=short_lived.child ||
            !WIFEXITED(status) || WEXITSTATUS(status)!=37) rc=17;
        struct pollfd p={.fd=short_lived.master,.events=POLLIN};
        if (poll(&p,1,500)!=1 || !(p.revents&POLLHUP)) {
            fprintf(stderr,"pipe child exited but PTY hangup missing while peer alive (events=%d)\n",p.revents);
            rc=18;
        }
        close(short_lived.master);
    }
    if (!live || write(peer.master,"finish\n",7)!=7 || !reap(peer)) return 19;
    return rc;
}
#endif

int main(int argc, char **argv)
{
    if (argc == 2) {
        struct winsize size;
        if (ioctl(STDIN_FILENO, TIOCGWINSZ, &size) || size.ws_col != 93 || size.ws_row != 27)
            return 2;
        if (fcntl(atoi(argv[1]), F_GETFD) != -1 || errno != EBADF) return 3;
        return 0;
    }

    char *first_args[] = {"/bin/sh", "-c", "exit 0", NULL};
    PosixPtyOptions options = {first_args, NULL, 80, 24, false, false, NULL, false, NULL, NULL, false};
    PosixPty first, second;
    if (!spawn_posix_pty(&options, &first)) return 1;
    char fd[32];
    snprintf(fd, sizeof fd, "%d", first.master);
    char *second_args[] = {argv[0], fd, NULL};
    options.argv = second_args;
    options.columns = 93;
    options.rows = 27;
    int ok = spawn_posix_pty(&options, &second) && reap(second);
    if (!reap(first) || !ok) return 1;
    options.confirm_exec = true;
    options.argv = first_args;
    if (!spawn_posix_pty(&options, &first) || !reap(first)) return 4;
    options.working_directory = "/dev/null/invalid";
    if (spawn_posix_pty(&options, &first) || errno != ENOTDIR) return 5;
    options.working_directory = NULL;
    char *missing[] = {"/dev/null/invalid", NULL};
    options.argv = missing;
    if (spawn_posix_pty(&options, &first) || errno != ENOTDIR) return 6;
    int input[2],output[2];
    if (pipe(input) || pipe(output)) return 8;
    for (int i=0;i<2;++i)
        if (fcntl(input[i],F_SETFD,FD_CLOEXEC) || fcntl(output[i],F_SETFD,FD_CLOEXEC)) return 14;
    const int streams[] = {input[0],output[1],output[1]};
    options.streams = streams;
    options.pipe_io = options.pipe_error = true;
    options.guard_group = true;
    if (spawn_posix_pty(&options,&first) || errno != ENOTDIR) return 9;
    if (waitpid(-1,NULL,WNOHANG)!=-1 || errno!=ECHILD) return 14;
    options.guard_group = false;
    if (write(input[1],"42\n",3) != 3) return 10;
    close(input[1]);
    char *retry[] = {"/bin/sh","-c","read -r n && echo \"$n\" && exit \"$n\"",NULL};
    options.argv = retry;
    if (!spawn_posix_pty(&options,&first)) return 11;
    close(input[0]);
    close(output[1]);
    int status;
    if (waitpid(first.child,&status,0) != first.child || !WIFEXITED(status) ||
        WEXITSTATUS(status) != 42) return 12;
    close(first.master);
    char reply[8];
    if (read(output[0],reply,sizeof reply) != 3 || memcmp(reply,"42\n",3) ||
        read(output[0],reply,sizeof reply) != 0) return 13;
    close(output[0]);
    if (waitpid(-1, NULL, WNOHANG) != -1 || errno != ECHILD) return 7;
#ifdef __linux__
    return overlap();
#else
    return 0;
#endif
}
