#include "platform/posix_session.h"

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
