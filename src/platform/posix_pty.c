#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#else
#define _GNU_SOURCE
#endif
#include "platform/posix_pty.h"
#include <errno.h>
#include <fcntl.h>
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

bool spawn_posix_pty(const PosixPtyOptions *options, PosixPty *pty)
{
    if (!options || !pty || !options->argv || !options->argv[0] || !*options->argv[0]) {
        errno = EINVAL;
        return false;
    }
    int master, slave;
    struct winsize size = {.ws_col = options->columns, .ws_row = options->rows};
    if (openpty(&master, &slave, NULL, NULL, &size) != 0) return false;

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

    /* Other sessions must not keep this terminal open across exec. */
    if (fcntl(master, F_SETFD, FD_CLOEXEC) < 0) goto fail;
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
            while (waitpid(child, NULL, 0) < 0 && errno == EINTR) {}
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
