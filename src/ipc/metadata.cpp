#include "ipc/share.h"
#include "common/diagnostic.h"
#include "ipc/local_transport.h"
#include "ipc/session_protocol.h"
#include <array>
#include <chrono>
#include <cstdio>
#include <thread>
#include <future>
#include <condition_variable>
#include <mutex>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/socket.h>
#include <unistd.h>
#ifdef __APPLE__
#include <sys/un.h>
#endif
#endif

namespace {
using namespace termole::ipc;
std::atomic_bool stop{false};
std::thread listener;

std::string endpoint(uint32_t pid)
{
    return "meta-" + std::to_string(pid);
}

} // namespace

bool termole::ipc::expected_peer(LocalHandle handle, uint32_t pid)
{
#ifdef _WIN32
    ULONG owner = 0;
    return GetNamedPipeServerProcessId(handle, &owner) && owner == pid;
#elif defined(__APPLE__)
    pid_t owner = 0;
    socklen_t length = sizeof(owner);
    return !getsockopt(handle, SOL_LOCAL, LOCAL_PEERPID, &owner, &length) &&
           static_cast<uint32_t>(owner) == pid;
#else
    ucred peer{};
    socklen_t length = sizeof(peer);
    return !getsockopt(handle, SOL_SOCKET, SO_PEERCRED, &peer, &length) &&
           peer.uid == geteuid() && static_cast<uint32_t>(peer.pid) == pid;
#endif
}

namespace {
// This endpoint only emits fixed-size discovery metadata. No screen or input
// operations are exposed through the old IPC protocol.
using Packet = std::array<uint8_t, TERMOLE_IPC_HEADER_SIZE + 13>;
constexpr uint8_t metadata = 0x31;
Packet encode(share_identity id)
{
    Packet bytes{};
    termole_ipc_write_header(bytes.data(), {13, metadata, TERMOLE_IPC_VERSION});
    termole_ipc_store_u32(bytes.data() + 8, id.pid);
    termole_ipc_store_u32(bytes.data() + 12, static_cast<uint32_t>(id.instance));
    termole_ipc_store_u32(bytes.data() + 16, static_cast<uint32_t>(id.instance >> 32));
    bytes[20] = id.pipe_io;
    return bytes;
}
}

bool metadata_start(share_identity id)
try {
    if (listener.joinable()) return false;
    stop = false;
    std::promise<bool> startup;
    auto result = startup.get_future();
    listener = std::thread([id, startup = std::move(startup)]() mutable {
        bool started = false;
        auto ready = [&] { started = true; startup.set_value(true); };
        try {
            std::string error;
            const auto packet = encode(id);
            auto serve = [&](termole::ipc::LocalHandle handle) {
                uint8_t ack;
                if (send_bytes(handle, packet)) read_bytes(handle, {&ack, 1});
                return !stop.load();
            };
            if (!run_local_listener(endpoint(id.pid), serve, stop, ready, error))
                std::fprintf(stderr, "termole: metadata listener: %s\n", error.c_str());
        } catch (...) {
            std::fputs("termole: metadata listener failed\n", stderr);
        }
        if (!started) startup.set_value(false);
    });
    if (result.get()) return true;
    listener.join();
    return false;
} catch (...) { metadata_stop(); return false; }

void metadata_stop()
{
    stop = true;
    if (listener.joinable()) listener.join();
}

bool metadata_query(uint32_t pid, share_identity *out)
try {
    std::string error;
    termole::ipc::LocalHandle handle = invalid_handle;
    for (int i = 0; i < 25; ++i) {
        handle = connect_local(endpoint(pid), error);
        if (handle != invalid_handle) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (handle == invalid_handle) return false;
    Packet packet{};
    const bool ok = expected_peer(handle, pid) && read_bytes(handle, packet);
    const uint8_t ack = TERMOLE_IPC_OK;
    if (ok) send_bytes(handle, {&ack, 1});
    close_local(handle);
    termole_ipc_header header{};
    if (!ok || !termole_ipc_read_header(packet.data(), &header) ||
        header.version != TERMOLE_IPC_VERSION || header.type != metadata || header.size != 13 ||
        termole_ipc_load_u32(packet.data()+8) != pid || packet[20] > 1) return false;
    out->pid = pid;
    out->instance = termole_ipc_load_u32(packet.data()+12) |
        (static_cast<uint64_t>(termole_ipc_load_u32(packet.data()+16)) << 32);
    out->pipe_io = packet[20] != 0;
    return true;
} catch (...) { return false; }

namespace {
enum Reply : uint8_t { success, missing, no_source, failed, waiting };
std::string reload_name(uint32_t pid) { return "reload-"+std::to_string(pid); }

// The listener only coordinates votes. Configuration and script contexts
// never leave the window thread. Membership is frozen at request receipt.
struct Reload {
    std::mutex mutex;
    std::condition_variable changed;
    reload_window *windows=nullptr;
    unsigned votes=0, pending=0, grids=0;
    bool rejected=false, cleared=false;
    std::atomic_bool stopping{false};
    std::thread thread;

    void abort_prepare()
    {
        rejected=true;
        for (auto *p=windows;p;p=p->next) p->requested=false;
        votes=0;
        changed.notify_all();
    }

    Reply request(termole::ipc::LocalHandle handle)
    {
        std::unique_lock lock(mutex);
        if (!windows) return missing;
        if (pending) return failed;
        cleared=false;
        grids=0;
        rejected=false;
        for (auto *p=windows;p;p=p->next)
            if (p->source) { p->requested=true; ++votes; }
        if (!votes) return no_source;
        auto limit=std::chrono::steady_clock::now()+std::chrono::seconds(10);
        while (votes || pending) {
            if (changed.wait_for(lock,std::chrono::milliseconds(200))!=std::cv_status::timeout)
                continue;
            const uint8_t tick=waiting;
            lock.unlock();
            bool live=send_bytes(handle,{&tick,1});
            lock.lock();
            if (stopping || !live || std::chrono::steady_clock::now()>=limit) {
                if (votes) abort_prepare();
                if (grids) { rejected=true; changed.notify_all(); }
                return failed;
            }
        }
        return rejected ? failed : success;
    }

    void listen()
    {
        try {
#ifdef _WIN32
            auto pid=GetCurrentProcessId();
#else
            auto pid=getpid();
#endif
            std::string error;
            auto serve=[&](termole::ipc::LocalHandle handle) {
                uint8_t command;
                if (read_bytes(handle,{&command,1}) && command==1) {
                    const uint8_t reply=request(handle);
                    if (send_bytes(handle,{&reply,1})) read_bytes(handle,{&command,1});
                }
                close_local(handle);
                return !stopping.load();
            };
            if (!run_local_listener(reload_name(pid),serve,stopping,[]{},error,true))
                std::fprintf(stderr,"termole: reload: %s\n",error.c_str());
        } catch (...) { std::fputs("termole: reload listener failed\n",stderr); }
    }

    ~Reload() {
        stopping=true;
        if (thread.joinable()) thread.join();
    }
};
Reload coordinator;
}

void reload_attach(reload_window *w,bool source)
{
    auto &c=coordinator;
    std::lock_guard lock(c.mutex);
    *w={c.windows,source,false,false,false};
    c.windows=w;
    try {
        if (!c.thread.joinable()) c.thread=std::thread(&Reload::listen,&c);
    } catch (...) { std::fputs("termole: cannot start reload listener\n",stderr); }
}

void reload_detach(reload_window *w)
{
    auto &c=coordinator;
    std::lock_guard lock(c.mutex);
    if (w->requested || w->preparing) c.abort_prepare();
    if (w->preparing || w->applying) { --c.pending; c.rejected=true; c.changed.notify_all(); }
    auto **p=&c.windows;
    while (*p && *p!=w) p=&(*p)->next;
    if (*p) *p=w->next;
}

bool reload_take(reload_window *w)
{
    std::lock_guard lock(coordinator.mutex);
    if (!w->requested) return false;
    w->requested=false;
    ++coordinator.pending;
    w->preparing=true;
    return true;
}

bool reload_vote(reload_window *w,bool valid)
{
    auto &c=coordinator;
    std::unique_lock lock(c.mutex);
    if (!valid) c.abort_prepare();
    if (c.votes && !--c.votes) {
        c.grids=c.pending;
        for (auto *p=c.windows;p;p=p->next)
            if (p->preparing) p->applying=true;
        c.changed.notify_all();
    }
    c.changed.wait(lock,[&]{ return !c.votes; });
    w->preparing=false;
    return w->applying;
}

// X11 can still fail to resize a PTY after every font has been prepared.
// Keep old configurations live until the entire group has resized.
bool reload_grid_ready(bool valid)
{
    auto &c=coordinator;
    std::unique_lock lock(c.mutex);
    if (!valid) c.rejected=true;
    --c.grids;
    if (!c.grids || c.rejected) {
        c.changed.notify_all();
    } else {
        c.changed.wait(lock,[&]{return c.rejected || !c.grids;});
    }
    return !c.rejected;
}

// Called after validation, before dispatching any new realm's reload event.
void reload_clear_once(void (*clear)(uint32_t))
{
    std::lock_guard lock(coordinator.mutex);
    if (!coordinator.cleared) {
        clear(0);
        coordinator.cleared=true;
    }
}

void reload_done(reload_window *w,bool applied)
{
    auto &c=coordinator;
    std::lock_guard lock(c.mutex);
    w->applying=false;
    if (!applied) c.rejected=true;
    --c.pending;
    c.changed.notify_all();
}

int reload_client(uint32_t pid)
try {
    std::string error;
    termole::ipc::LocalHandle handle=invalid_handle;
    for (int i=0;i<25;++i) {
        handle=connect_local(reload_name(pid),error);
        if (handle!=invalid_handle) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    uint8_t reply=missing;
    if (handle!=invalid_handle) {
        const uint8_t command=1;
        if (expected_peer(handle,pid) && send_bytes(handle,{&command,1})) {
            do {
                if (!read_bytes(handle,{&reply,1})) { reply=failed; break; }
            } while (reply==waiting);
            send_bytes(handle,{&command,1});
        }
        close_local(handle);
    }
    if (reply==success) return 0;
    app_log(APP_ERROR,"termole: %s\n",reply==missing ? "WindowNotFound" :
            reply==no_source ? "NoConfigSource" : "ReloadFailed");
    return 1;
} catch (...) { return 1; }
