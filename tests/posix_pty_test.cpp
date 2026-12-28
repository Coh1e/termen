#include "platform/pty.h"

#include <cstdio>
#include <cstring>
#include <string>
#ifdef __linux__
#include <cerrno>
#include <poll.h>
#include <termios.h>
#include <unistd.h>
#endif

static int failures = 0;

static void check(bool condition, const char* what)
{
    if (condition) std::printf("PASS: %s\n", what);
    else {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

#ifdef __linux__
static constexpr size_t first_write = 4095;
static constexpr size_t read_capacity = 128 * 1024;

static std::string burst_data()
{
    std::string bytes(first_write + 2 * read_capacity + 317, '\0');
    for (size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<char>((i * 37 + i / 251 + i / 65521) & 255);
    return bytes + "END-OF-RAW-PTY";
}

static bool write_block(const char *data, size_t size)
{
    while (size) {
        const auto n = ::write(STDOUT_FILENO, data, size);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        data += n;
        size -= static_cast<size_t>(n);
    }
    return true;
}

static int burst_child()
{
    // Only the PTY backend's new session leader may change its slave mode.
    if (getsid(0) != getpid() || tcgetsid(STDIN_FILENO) != getpid()) return 19;
    termios mode{};
    if (tcgetattr(STDIN_FILENO, &mode)) return 20;
    cfmakeraw(&mode);
    if (tcsetattr(STDIN_FILENO, TCSANOW, &mode)) return 21;
    const auto bytes = burst_data();
    if (!write_block(bytes.data(), first_write)) return 22;
    // A drain that waits for a second block would deadlock this exchange.
    pollfd input{STDIN_FILENO, POLLIN, 0};
    if (poll(&input, 1, 5000) != 1 || !(input.revents & POLLIN) || std::getchar() != '!') return 23;
    const size_t rest = bytes.size() - first_write;
    if (!write_block(bytes.data() + first_write, rest)) return 24;
    return 17;
}

static void check_burst(const char *exe)
{
    using namespace termole::platform;
    PtyOptions options;
    options.arguments = {exe, "--raw-burst"};
    std::string error;
    auto pty = Pty::spawn(options, error);
    check(pty != nullptr, "spawn raw PTY burst child");
    if (!pty) return;

    const auto expected = burst_data();
    std::string buffer(read_capacity, '\0');
    size_t received = 0;
    bool acknowledged = false;
    for (;;) {
        // Always offer the full buffer, including before the acknowledgement.
        // Neither transport reads nor writes have to preserve block boundaries.
        const auto n = pty->read(buffer.data(), buffer.size());
        if (!n) break;
        if (n < 0 || static_cast<size_t>(n) > expected.size() - received ||
            std::memcmp(buffer.data(), expected.data() + received, static_cast<size_t>(n))) {
            std::fprintf(stderr, "raw PTY mismatch after %zu bytes, read=%zd\n", received, n);
            ++failures;
            return;
        }
        received += static_cast<size_t>(n);
        if (!acknowledged && received == first_write) {
            acknowledged = pty->write("!", 1) == 1;
            check(acknowledged, "acknowledge 4095 bytes before child sends the burst");
            if (!acknowledged) return;
        }
    }
    check(acknowledged && received == expected.size(), "raw PTY preserves burst and tail through EOF");
    check(pty->wait() == 17, "burst child exit code preserved");
}
#endif

int main([[maybe_unused]] int argc, [[maybe_unused]] char **argv)
{
#ifdef __linux__
    if (argc == 2 && std::strcmp(argv[1], "--raw-burst") == 0) return burst_child();
    check_burst(argv[0]);
#endif
    using namespace termole::platform;
    PtyOptions options;
    options.arguments = { "/bin/sh", "-c", "printf POSIX-PTY-OK; exit 7" };
    options.columns = 100;
    options.rows = 30;

    std::string error;
    auto pty = Pty::spawn(options, error);
    check(pty != nullptr, "spawn posix pty");
    if (!pty) return 1;

    std::string output;
    char buffer[256];
    for (;;) {
        const ssize_t read = pty->read(buffer, sizeof(buffer));
        if (read <= 0) break;
        output.append(buffer, static_cast<size_t>(read));
    }
    check(output.find("POSIX-PTY-OK") != std::string::npos, "child output arrives");
    check(pty->wait() == 7, "child exit code preserved");
    pty->close();

    if (failures != 0) {
        std::fprintf(stderr, "%d posix pty check(s) failed\n", failures);
        return 1;
    }
    std::printf("PASS: posix pty\n");
    return 0;
}
