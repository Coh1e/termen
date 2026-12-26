#include "platform/posix_session.h"

#ifdef __linux__
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#endif
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

static int failures = 0;

static void check(bool condition, const char* what)
{
    if (condition) std::printf("PASS: %s\n", what);
    else {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

int main()
{
    using namespace termole::platform;
    PosixSessionOptions options;
    options.arguments = { "/bin/sh" };
    options.columns = 80;
    options.rows = 24;
    std::string error;
    auto session = PosixSession::create(options, error);
    check(session != nullptr, "create posix session");
    if (!session) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }

    check(session->resize(100, 30, error), "resize posix session");
    check(session->write("echo POSIX-READY\r\n", error), "write command to posix session");
    check(session->write("stty size\r\n", error), "request pty size");

    bool ready = false;
    for (int attempt = 0; attempt < 50; ++attempt) {
        if (session->text().find("POSIX-READY") != std::string::npos) {
            ready = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    check(ready, "interactive shell output reaches the core");

    bool sized = false;
    for (int attempt = 0; attempt < 50; ++attempt) {
        if (session->text().find("30 100") != std::string::npos) {
            sized = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    check(sized, "pty resize reaches the child (stty size)");
    check(session->write("printf '\\033[?2026hSYNC-%s' HELD\r",error),"start synchronized output");
    for (int i=0;i<50 && session->text().find("SYNC-HELD")==std::string::npos;++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    check(session->text().find("SYNC-HELD")!=std::string::npos && !session->frame_after(0),
          "parser consumes held output without presenting a partial frame");
    std::this_thread::sleep_for(std::chrono::milliseconds(1050));
    check(session->frame_after(0).has_value(),"idle PTY publishes held frame after timeout");
    check(session->command_output().empty(),"no unmarked command output");
    check(session->write("printf '\\033]133;C\\007SESSION-OUT\\033]133;D;0\\007\\r\\033]133;A\\007OVERWRITTEN\\n'\r",error),
          "emit shell integration markers");
    for (int i=0;i<100 && session->command_output().empty();++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    check(session->command_output()=="SESSION-OUT","command output survives prompt redraw");

    check(session->write("printf '\344\270\255\346\226\207\n'\r\n", error),
          "write utf-8 text to posix session");
    bool utf8 = false;
    for (int attempt = 0; attempt < 50; ++attempt) {
        if (session->text().find("\xe4\xb8\xad\xe6\x96\x87") != std::string::npos) {
            utf8 = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    check(utf8, "utf-8 text reaches the core");

    check(session->write("exit 7\r\n", error), "write exit to posix session");
    check(session->wait() == 7, "interactive shell exit code");
    check(!session->write("late input", error), "reject a write after shell exit");

#ifdef __linux__
    options.arguments = {"/bin/sh","-c","read first; stty -echo || exit 8; printf 'notified'; read second; exit 9"};
    auto notify=PosixSession::create(options,error);
    check(notify!=nullptr,"create notification session");
    if (notify) {
        int fd=notify->output_fd();
        check(fd>=0 && fd==notify->output_fd() && (fcntl(fd,F_GETFD)&FD_CLOEXEC) &&
              (fcntl(fd,F_GETFL)&O_NONBLOCK),"one nonblocking close-on-exec descriptor");
        struct pollfd event={fd,POLLIN,0};
        uint64_t count=0;
        check(poll(&event,1,50)==0,"idle session does not signal output");
        check(notify->write("first\n",error),"release first read");
        bool observed=false;
        for (int i=0;i<10 && !observed;++i) {
            if (poll(&event,1,1000)!=1 || read(fd,&count,sizeof count)!=sizeof count) break;
            observed=count && notify->text().find("notified")!=std::string::npos;
        }
        check(observed,"wake after VT receives output");
        check(poll(&event,1,50)==0,"notification drained before silent exit");
        check(notify->write("second\n",error) && notify->wait()==9,"finish notification session");
        check(poll(&event,1,0)==1 && read(fd,&count,sizeof count)==sizeof count &&
              count==1 && poll(&event,1,0)==0,"silent exit wakes once");
        notify.reset();
        check(fcntl(fd,F_GETFD)<0 && errno==EBADF,"session releases event descriptor");
    }
#endif
    options.rows = 2;
    options.arguments = { "/bin/sh", "-c", "printf 'one\\ntwo\\nthree\\nfour\\nfive'; read input" };
    auto history = PosixSession::create(options, error);
    check(history != nullptr, "create history session");
    if (history) {
        for (int i = 0; i < 100 && history->text() != "four\nfive"; ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        auto live = history->frame_after(0);
        check(live && live->cursor_visible && history->text() == "four\nfive", "live bottom");
        history->scroll(-3);
        auto top = history->frame_after(live ? live->revision : 0);
        check(top && !top->cursor_visible && history->text() == "one\ntwo", "wheel into primary history");
        history->scroll(3);
        auto bottom = history->frame_after(top ? top->revision : 0);
        check(bottom && bottom->cursor_visible && history->text() == "four\nfive", "wheel back to live grid");
        check(history->write("\n", error) && history->wait() == 0, "finish history session");
    }
    options.rows = 24;
    options.arguments = { "/bin/sh", "-c", "trap '' HUP; stty raw -echo; printf 'SESSION-ACTIVE'; sleep 60" };
    auto active = PosixSession::create(options, error);
    check(active != nullptr, "create a session while testing shutdown");
    if (active) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (active->text().find("SESSION-ACTIVE") == std::string::npos &&
               std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        check(active->text().find("SESSION-ACTIVE") != std::string::npos,
              "the child is running before the session is closed");
        const auto started = std::chrono::steady_clock::now();
        check(active->write(std::string(1024 * 1024, 'x'), error), "queue paste while child does not read");
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        check(active->running(), "blocked input leaves window responsive");
        check(!active->write(std::string(32 * 1024 * 1024, 'y'), error),
              "reject a whole input batch when the queue is saturated");
        check(active->running(), "queue saturation does not kill the child");
        active.reset();
        check(std::chrono::steady_clock::now() - started < std::chrono::seconds(2),
              "destroy cancels the reader and blocked writer and reaps a running shell promptly");
    }

    if (failures != 0) {
        std::fprintf(stderr, "%d posix interactive check(s) failed\n", failures);
        return 1;
    }
    std::printf("PASS: posix interactive session\n");
    return 0;
}
