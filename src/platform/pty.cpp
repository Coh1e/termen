#include "platform/pty.h"

#if defined(_WIN32)
#include "platform/windows_pty.h"

namespace termole::platform {
std::unique_ptr<Pty> Pty::spawn(const PtyOptions& options, std::string& error)
{
    return WindowsPty::spawn(options, error);
}
} // namespace termole::platform
#else
#include "platform/posix_pty.h"
#include "platform/terminal_environment.h"
#include <algorithm>
#include <filesystem>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
#ifdef __linux__
#include <sys/syscall.h>
#endif
#include <unistd.h>
#ifdef __APPLE__
#include <crt_externs.h>
#define environ (*_NSGetEnviron())
#endif

#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <mutex>
#include <thread>

namespace termole::platform {

namespace {

class PosixPtyBackend final : public Pty {
public:
    PosixPtyBackend() = default;

    ~PosixPtyBackend() override
    {
        close();
        (void)wait();
        if (root_fd_ >= 0) ::close(root_fd_);
        if (pty_.master >= 0) ::close(pty_.master);
        if (cancel_[0] >= 0) ::close(cancel_[0]);
        if (cancel_[1] >= 0) ::close(cancel_[1]);
    }

    bool start(const PtyOptions& options, std::string& error)
    {
        if (::pipe(cancel_) != 0) {
            error = std::string("pipe: ") + std::strerror(errno);
            return false;
        }
        for (const int fd : cancel_) {
            if (::fcntl(fd, F_SETFD, FD_CLOEXEC) == -1) {
                error = std::string("fcntl: ") + std::strerror(errno);
                return false;
            }
        }
        std::vector<char*> argv;
        argv.reserve(options.arguments.size() + 1);
        for (const auto& argument : options.arguments)
            argv.push_back(const_cast<char*>(argument.c_str()));
        argv.push_back(nullptr);
        const char *image = argv[0];
        std::string login_name;
        if (options.login_shell && !options.pipe_io && image && *image) {
            login_name = std::string("-") + image;
            argv[0] = login_name.data();
        }
        // Prepare storage before fork. Only the child switches environ, so
        // execvp also searches the overridden PATH without changing the host.
        std::vector<char*> environment;
        for (char **p = client_environment ? client_environment : environ; p && *p; ++p) {
            std::string_view entry(*p);
            auto key = entry.substr(0, entry.find('='));
            if (key != "COLORTERM" && key != "PWD" &&
                std::ranges::find(outer_terminal_keys, key) == std::end(outer_terminal_keys))
                environment.push_back(*p);
        }
        std::string color = "COLORTERM=truecolor";
        environment.push_back(color.data());
        std::error_code ec;
        auto cwd = std::filesystem::canonical(options.working_directory.empty() ? "." : options.working_directory, ec);
        std::string pwd = "PWD=" + cwd.string();
        if (!ec) environment.push_back(pwd.data());
        for (const auto& entry : options.environment) {
            auto sep = entry.find('=');
            if (!sep || sep == std::string::npos) {
                error = "environment entries must be KEY=VALUE";
                return false;
            }
            std::erase_if(environment, [&](const char *old) {
                return std::strncmp(old, entry.c_str(), sep + 1) == 0;
            });
            environment.push_back(const_cast<char*>(entry.c_str()));
        }
        environment.push_back(nullptr);
        const PosixPtyOptions request{argv.data(), options.working_directory.c_str(),
            options.columns, options.rows, options.pipe_io, options.pipe_error,
            environment.data(), options.confirm_exec, options.streams, image, options.streams && options.pipe_io};
        guarded_ = request.guard_group;
        if (spawn_posix_pty(&request, &pty_)) {
#if defined(__linux__) && defined(SYS_pidfd_open)
            root_fd_ = static_cast<int>(::syscall(SYS_pidfd_open,pty_.child,0));
#endif
            int flags = ::fcntl(pty_.master, F_GETFL);
            if (flags >= 0 && ::fcntl(pty_.master, F_SETFL, flags | O_NONBLOCK) == 0) return true;
            error = std::string("fcntl PTY: ") + std::strerror(errno);
            return false;
        }
        error = std::string("spawn PTY: ") + std::strerror(errno);
        return false;
    }

    ssize_t read(void* buffer, size_t capacity) override
    {
        while (!closed_.load()) {
            // The slave can stay open in descendants after the shell dies.
            // On older kernels without pidfds, check for exit on idle polls.
            pollfd sources[]{ { cancel_[0], POLLIN, 0 }, { pty_.master, POLLIN, 0 },
                              { root_exited_ ? -1 : root_fd_, POLLIN, 0 } };
            const int ready = ::poll(sources, 3, root_fd_ < 0 && !root_exited_ ? 250 : -1);
            if (ready < 0 && errno == EINTR) continue;
            if (ready < 0) return -1;
            if (sources[0].revents) return 0;
            if (!root_exited_ && (sources[2].revents || root_fd_ < 0)) {
                std::lock_guard lock(child_mutex_);
                root_exited_ = stop_remaining_group();
            }
            if (!sources[1].revents) continue;
            const auto bytes = ::read(pty_.master, buffer, capacity);
            if (bytes < 0 && (errno == EINTR || errno == EAGAIN)) continue;
#ifdef __linux__
            // Drain an already queued burst without waiting for more input.
            // Bound the work before polling cancellation and child exit again.
            if (bytes >= 4095) {
                size_t used = static_cast<size_t>(bytes);
                for (unsigned i = 1; i < 32 && used < capacity && !closed_.load(); ++i) {
                    const auto more = ::read(pty_.master, static_cast<char*>(buffer) + used, capacity - used);
                    if (more <= 0) break;
                    used += static_cast<size_t>(more);
                }
                return static_cast<ssize_t>(used);
            }
#endif
            return bytes < 0 && errno == EIO ? 0 : bytes;
        }
        return 0;
    }
    ssize_t write(const void* data, size_t size) override
    {
        size_t done = 0;
        while (done < size && !closed_.load()) {
            pollfd sources[]{ { cancel_[0], POLLIN, 0 }, { pty_.master, POLLOUT, 0 } };
            int ready = ::poll(sources, 2, -1);
            if (ready < 0 && errno == EINTR) continue;
            if (ready <= 0 || sources[0].revents || !(sources[1].revents & POLLOUT)) break;
            const auto n = ::write(pty_.master, static_cast<const char *>(data) + done, size - done);
            if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
            if (n <= 0) break;
            done += static_cast<size_t>(n);
        }
        return done || !size ? static_cast<ssize_t>(done) : -1;
    }
    bool resize(unsigned short columns, unsigned short rows, std::string& error) override
    {
        if (closed_.load()) {
            error = "pty is closed";
            return false;
        }
        if (resize_posix_pty(pty_.master, columns, rows)) return true;
        error = std::string("TIOCSWINSZ: ") + std::strerror(errno);
        return false;
    }
    int wait() override
    {
        for (;;) {
            {
                std::lock_guard lock(child_mutex_);
                if (pty_.child <= 0) return exit_code_;
                int status = 0;
                const pid_t waited = stop_remaining_group() ? ::waitpid(pty_.child, &status, WNOHANG) : 0;
                if (waited == pty_.child || (waited == -1 && errno != EINTR)) {
#ifdef __linux__
                    if (guarded_ && waited == pty_.child)
                        while (::waitpid(-pty_.child,nullptr,0)<0 && errno==EINTR) {}
#endif
                    pty_.child = -1;
                    if (waited > 0 && WIFEXITED(status)) exit_code_ = WEXITSTATUS(status);
                    if (waited > 0 && WIFSIGNALED(status)) exit_code_ = (hanging_up_ ? 0 : 128) + WTERMSIG(status);
                    return exit_code_;
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    // Interactive window close only. Keep the reader draining output while
    // the foreground application saves its state. Generic teardown stays
    // immediate for broken pipes, startup failures and disconnected callers.
    void hangup() override
    {
        using namespace std::chrono;
        std::unique_lock lock(child_mutex_);
        if (pty_.child <= 0 || stop_remaining_group()) return;
        hanging_up_ = true;
        for (int sig : {SIGHUP, SIGTERM}) {
            const pid_t foreground = ::tcgetpgrp(pty_.master);
            if (foreground > 0 && foreground != pty_.child)
                (void)::kill(-foreground, sig);
            (void)::kill(-pty_.child, sig);
            const auto deadline = steady_clock::now() + seconds(30);
            while (!stop_remaining_group()) {
                if (steady_clock::now() >= deadline) break;
                lock.unlock();
                std::this_thread::sleep_for(milliseconds(10));
                lock.lock();
            }
            if (pty_.child <= 0 || stop_remaining_group()) return;
        }
        // close() performs the final SIGKILL under the same PID guard.
    }

    void close() override
    {
        if (closed_.exchange(true)) return;
        // A hangup wakes poll even when a signal interrupts shutdown.
        if (cancel_[1] >= 0) {
            ::close(cancel_[1]);
            cancel_[1] = -1;
        }
        std::lock_guard lock(child_mutex_);
        if (pty_.child <= 0) return;
        // The PTY master stays valid until the reader observes cancellation.
        // Stop both the foreground job and the shell before waiting for them.
        const pid_t foreground = ::tcgetpgrp(pty_.master);
        if (foreground > 0 && foreground != pty_.child)
            (void)::kill(-foreground, SIGKILL);
        if (::kill(-pty_.child, SIGKILL) != 0)
            (void)::kill(pty_.child, SIGKILL);
    }

private:
    // Hold child_mutex_ and leave the leader unreaped while signaling its
    // own process group. Its PID cannot be reused during this interval.
    bool stop_remaining_group()
    {
        if (pty_.child <= 0) return true;
        siginfo_t info{};
        if (::waitid(P_PID,pty_.child,&info,WEXITED|WNOHANG|WNOWAIT) < 0) {
            // If the OS cannot peek, fall back to waitpid. Never signal a
            // group whose leader we could not verify as our exited child.
            return errno != EINTR;
        }
        if (info.si_pid != pty_.child) return false;
        (void)::kill(-pty_.child,SIGKILL);
        return true;
    }
    int root_fd_ = -1;
    bool guarded_ = false;
    bool hanging_up_ = false; // protected by child_mutex_
    bool root_exited_ = false; // reader only
    PosixPty pty_{-1, -1};
    int cancel_[2]{ -1, -1 };
    std::atomic<bool> closed_{ false };
    std::mutex child_mutex_;
    int exit_code_ = -1;
};

} // namespace

std::unique_ptr<Pty> Pty::spawn(const PtyOptions& options, std::string& error)
{
    // execvp and chdir only see the prefix before an embedded NUL.
    const auto has_nul=[](const std::string& s) { return s.find('\0') != s.npos; };
    if (has_nul(options.working_directory) || std::ranges::any_of(options.arguments,has_nul) ||
        std::ranges::any_of(options.environment,has_nul)) {
        error = "embedded NUL in PTY launch options";
        return nullptr;
    }
    auto pty = std::make_unique<PosixPtyBackend>();
    if (!pty->start(options, error)) return nullptr;
    return pty;
}

} // namespace termole::platform
#endif
