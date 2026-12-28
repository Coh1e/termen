#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#else
#define _GNU_SOURCE
#endif
#include "platform/posix_pty.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#ifdef __APPLE__
#include <util.h>
#else
#include <pty.h>
#endif
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <signal.h>
#include <termios.h>
#include <unistd.h>
#ifdef __linux__
#include <sched.h>
#include <poll.h>
#include <sys/syscall.h>
#endif
#ifdef __APPLE__
#include <crt_externs.h>
#define environ (*_NSGetEnviron())
#else
extern char **environ;
#endif

bool resize_posix_pty(int master, unsigned short columns, unsigned short rows)
{
    struct winsize size = {.ws_col = columns, .ws_row = rows};
    return ioctl(master, TIOCSWINSZ, &size) == 0;
}

static void child_failure(int fd, int status)
{
    int error = errno;
    if (fd >= 0) {
        while (write(fd, &error, sizeof error) < 0 && errno == EINTR) {}
    }
    _exit(status);
}

#ifdef __linux__
/* The PTY leader can ignore SIGHUP, and a death signal on that leader
   alone cannot stop its descendants. Keep a sibling in the new session
   so it can signal its own group without looking up a possibly reused PID.
   CLONE_PARENT also keeps it out of the command's wait()/SIGCHLD stream. */
static int watch_server(void *arg)
{
    pid_t owner=*(const pid_t *)arg;
#ifdef SYS_close_range
    if (syscall(SYS_close_range,0u,~0u,0u)<0)
#endif
    {
        long limit=sysconf(_SC_OPEN_MAX);
        for (long fd=0;fd<limit;fd++) close((int)fd);
    }
    bool exited=false;
#ifdef SYS_pidfd_open
    struct pollfd server={.fd=(int)syscall(SYS_pidfd_open,owner,0),.events=POLLIN};
    // Verify the parent after opening the descriptor in case it already exited.
    if (server.fd>=0 && getppid()==owner) {
        int ready;
        do { ready=poll(&server,1,-1); } while (ready<0 && errno==EINTR);
        exited=ready>0 && (server.revents&POLLIN);
    }
#endif
    // Older kernels and restricted environments may not support pidfds.
    while (!exited && getppid()==owner) poll(NULL,0,250);
    kill(0,SIGKILL);
    _exit(1);
}

static int guard_group(pid_t owner)
{
    _Alignas(16) unsigned char stack[32768];
    sigset_t all,previous;
    sigfillset(&all);
    if (sigprocmask(SIG_SETMASK,&all,&previous)<0) return -1;
    int guard=clone(watch_server,stack+sizeof stack,CLONE_PARENT|SIGCHLD,&owner);
    if (sigprocmask(SIG_SETMASK,&previous,NULL)<0) return -1;
    return guard;
}
#endif

/* A hosted server can fork another window at any point. Both PTY ends
   must be close-on-exec before a concurrent child can inherit them. */
static bool open_pair(int *master,int *slave,struct winsize *size)
{
#ifdef __linux__
    *master=posix_openpt(O_RDWR|O_NOCTTY|O_CLOEXEC);
    if (*master<0) return false;
    *slave=-1;
    if (grantpt(*master)<0 || unlockpt(*master)<0) goto fail;
#ifdef TIOCGPTPEER
    *slave=ioctl(*master,TIOCGPTPEER,O_RDWR|O_NOCTTY|O_CLOEXEC);
    if (*slave<0 && errno!=EINVAL && errno!=ENOTTY && errno!=ENOSYS) goto fail;
#endif
    if (*slave<0) {
        char path[128];
        int error=ptsname_r(*master,path,sizeof path);
        if (error) { errno=error; goto fail; }
        *slave=open(path,O_RDWR|O_NOCTTY|O_CLOEXEC);
        if (*slave<0) goto fail;
    }
    if (ioctl(*slave,TIOCSWINSZ,size)<0) goto fail;
#else
    if (openpty(master,slave,NULL,NULL,size)!=0) return false;
    if (fcntl(*master,F_SETFD,FD_CLOEXEC)<0 || fcntl(*slave,F_SETFD,FD_CLOEXEC)<0) goto fail;
#endif
    /* dup2(fd,fd) would leave FD_CLOEXEC set. Keep the source out of
       the standard streams even if the launcher closed one of them. */
    if (*slave<=STDERR_FILENO) {
        int moved=fcntl(*slave,F_DUPFD_CLOEXEC,3);
        if (moved<0) goto fail;
        close(*slave);
        *slave=moved;
    }
    return true;
fail: {
        int saved=errno;
        if (*slave>=0) close(*slave);
        close(*master);
        errno=saved;
        return false;
    }
}

bool spawn_posix_pty(const PosixPtyOptions *options, PosixPty *pty)
{
    if (!options || !pty || !options->argv || !options->argv[0] || !*options->argv[0]) {
        errno = EINVAL;
        return false;
    }
    int master, slave;
    struct winsize size = {.ws_col = options->columns, .ws_row = options->rows};
    if (!open_pair(&master,&slave,&size)) return false;

    int report[2] = {-1, -1};
    if (options->confirm_exec) {
        /* Successful exec closes the writer before any user code can run. */
#ifdef __linux__
        if (pipe2(report, O_CLOEXEC) < 0) goto fail;
#else
        if (pipe(report) < 0 || fcntl(report[0], F_SETFD, FD_CLOEXEC) < 0 ||
            fcntl(report[1], F_SETFD, FD_CLOEXEC) < 0) goto fail;
#endif
    }

#ifdef __linux__
    const pid_t owner=getpid();
#endif
    pid_t child = fork();
    if (child < 0) goto fail;
    if (child == 0) {
        close(master);
        if (report[0] >= 0) close(report[0]);
        if (setsid() < 0 || ioctl(slave, TIOCSCTTY, 0) < 0) child_failure(report[1], 126);
        if (options->streams && options->pipe_io) {
            for (int i=0;i<(options->pipe_error ? 3 : 2);++i)
                if (dup2(options->streams[i],i)<0) child_failure(report[1],126);
        }
        if (!options->pipe_io && (dup2(slave, STDIN_FILENO) < 0 ||
                                 dup2(slave, STDOUT_FILENO) < 0)) child_failure(report[1], 126);
        if (!options->pipe_error && dup2(slave, STDERR_FILENO) < 0) child_failure(report[1], 126);
        if (slave > STDERR_FILENO) close(slave);
        if (options->working_directory && *options->working_directory &&
            chdir(options->working_directory) != 0) {
            child_failure(report[1], 126);
        }
#ifdef __linux__
        if (options->guard_group && guard_group(owner)<0) child_failure(report[1],126);
#endif
        if (options->environment) environ = options->environment;
        execvp(options->image ? options->image : options->argv[0], options->argv);
        child_failure(report[1], 127);
    }

    close(slave);
    if (options->confirm_exec) {
        close(report[1]);
        int error = 0;
        ssize_t n;
        do { n = read(report[0], &error, sizeof error); } while (n < 0 && errno == EINTR);
        if (n < 0) error = errno;
        close(report[0]);
        if (n != 0) {
            close(master);
            if (n < 0) kill(child, SIGKILL);
#ifdef __linux__
            if (options->guard_group) kill(-child,SIGKILL);
#endif
            while (waitpid(child, NULL, 0) < 0 && errno == EINTR) {}
#ifdef __linux__
            if (options->guard_group)
                while (waitpid(-child,NULL,0)<0 && errno==EINTR) {}
#endif
            errno = error ? error : EIO;
            return false;
        }
    }
    pty->master = master;
    pty->child = child;
    return true;

fail: {
        int saved = errno;
        if (report[0] >= 0) close(report[0]);
        if (report[1] >= 0) close(report[1]);
        close(master);
        close(slave);
        errno = saved;
        return false;
    }
}
