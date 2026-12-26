#include "ipc/share.h"
#include "ipc/hosted.h"
#include <algorithm>
#include <future>
#include <vector>
#include "ipc/session_protocol.h"

#include <array>
#include <cstdio>
#include <string>
#ifdef _WIN32
#include <windows.h>
#else
#include <csignal>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

std::string termole::ipc::host_endpoint(uint32_t pid) { return "host-"+std::to_string(pid); }

namespace {
using namespace termole::ipc;
std::atomic_bool stopping{false};
#ifndef _WIN32
static_assert(std::atomic_bool::is_always_lock_free);
void stop_server(int) { stopping.store(true); }
#endif

struct Announcement {
#ifdef _WIN32
    HANDLE file=INVALID_HANDLE_VALUE;
    ~Announcement() { if (file!=INVALID_HANDLE_VALUE) CloseHandle(file); }
#else
    int file=-1;
    const char *path=nullptr;
    ~Announcement() {
        if (file<0) return;
        struct stat current{},owned{};
        if (!fstat(file,&owned) && !lstat(path,&current) &&
            owned.st_dev==current.st_dev && owned.st_ino==current.st_ino)
            unlink(path);
        close(file);
    }
#endif
    bool publish(const share_char *target,uint32_t pid) {
        if (!target) return true;
        const auto line=std::to_string(pid)+"\n";
        if ((*target=='1' || *target=='2') && !target[1]) {
#ifdef _WIN32
            DWORD id=*target=='1' ? STD_OUTPUT_HANDLE : STD_ERROR_HANDLE;
            HANDLE stream=GetStdHandle(id);
            DWORD written=0;
            if (!WriteFile(stream,line.data(),static_cast<DWORD>(line.size()),&written,nullptr)
                || written!=line.size()) return false;
            DWORD type=GetFileType(stream);
            if (type==FILE_TYPE_PIPE || type==FILE_TYPE_DISK) {
                SetStdHandle(id,nullptr);
                CloseHandle(stream);
            }
#else
            int stream=*target=='1' ? STDOUT_FILENO : STDERR_FILENO;
            if (write(stream,line.data(),line.size())!=static_cast<ssize_t>(line.size())) return false;
            if (!isatty(stream)) {
                // Release the caller's pipe without letting the next accepted
                // socket reuse stdout/stderr and receive unrelated diagnostics.
                int sink=open("/dev/null",O_WRONLY|O_CLOEXEC);
                if (sink<0) return false;
                bool replaced=dup2(sink,stream)>=0;
                close(sink);
                if (!replaced) return false;
            }
#endif
            return true;
        }
        const auto *p=target;
        while (*p>='0' && *p<='9') ++p;
        if (!*p) return false;
#ifdef _WIN32
        file=CreateFileW(target,GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,
                         CREATE_NEW,FILE_FLAG_DELETE_ON_CLOSE,nullptr);
        DWORD written=0;
        return file!=INVALID_HANDLE_VALUE && GetFileType(file)==FILE_TYPE_DISK &&
               WriteFile(file,line.data(),static_cast<DWORD>(line.size()),&written,nullptr) &&
               written==line.size();
#else
        path=target;
        file=open(path,O_CREAT|O_WRONLY|O_EXCL|O_CLOEXEC,0600);
        return file>=0 && write(file,line.data(),line.size())==static_cast<ssize_t>(line.size());
#endif
    }
};

constexpr uint8_t list_sessions=0x32;
using Header=std::array<uint8_t,TERMOLE_IPC_HEADER_SIZE>;

void serve(termole::ipc::LocalHandle client,hosted_entry entry)
{
    Header bytes{};
    termole_ipc_header request{};
    if (!read_bytes(client,bytes) || !termole_ipc_read_header(bytes.data(),&request) ||
        request.version!=TERMOLE_IPC_VERSION) return;
    if (entry && request.type==open_window) {
        run_hosted(client,request.size,entry,stopping);
        return;
    }
    if (request.size || request.type!=list_sessions) return;
    // Hosted sessions are private unless explicitly shared.
    termole_ipc_write_header(bytes.data(),{0,TERMOLE_IPC_OK,TERMOLE_IPC_VERSION});
    uint8_t ack;
    if (send_bytes(client,bytes)) read_bytes(client,{&ack,1});
}
}

int server_run(const share_char *target,hosted_entry entry)
try {
#ifdef _WIN32
    uint32_t pid=GetCurrentProcessId();
#else
    uint32_t pid=getpid();
    std::signal(SIGINT,stop_server);
    std::signal(SIGTERM,stop_server);
    std::signal(SIGPIPE,SIG_IGN);
#endif
    Announcement announcement;
    std::string error;
    bool published=false;
    auto ready=[&] {
        published=announcement.publish(target,pid);
        if (!published) {
            std::fputs("termole: CreatePidFile\n",stderr);
            stopping=true;
        }
    };
    std::vector<std::future<void>> workers;
    workers.reserve(32);
    auto accept=[&](termole::ipc::LocalHandle client) {
        std::erase_if(workers,[](auto& task) {
            return task.wait_for(std::chrono::seconds(0))==std::future_status::ready;
        });
        if (workers.size()==32) close_local(client);
        else try {
            workers.emplace_back(std::async(std::launch::async,[client,entry] {
                try { serve(client,entry); } catch (...) {}
                close_local(client);
            }));
        } catch (...) { close_local(client); }
        return true;
    };
    if (!termole::ipc::run_local_listener(termole::ipc::host_endpoint(pid),accept,stopping,ready,error,true)) {
        stopping=true;
        std::fprintf(stderr,"termole: server: %s\n",error.c_str());
        return 1;
    }
    return published ? 0 : 1;
} catch (...) { return 1; }

bool server_list(uint32_t pid)
try {
    using namespace termole::ipc;
    std::string error;
    auto handle=connect_local(host_endpoint(pid),error);
    if (handle==invalid_handle) return false;
    Header bytes{};
    termole_ipc_write_header(bytes.data(),{0,list_sessions,TERMOLE_IPC_VERSION});
    termole_ipc_header reply{};
    bool ok=expected_peer(handle,pid) && send_bytes(handle,bytes) && read_bytes(handle,bytes) &&
        termole_ipc_read_header(bytes.data(),&reply) && reply.version==TERMOLE_IPC_VERSION &&
        reply.type==TERMOLE_IPC_OK && reply.size==0;
    const uint8_t ack=TERMOLE_IPC_OK;
    if (ok) send_bytes(handle,{&ack,1});
    close_local(handle);
    if (ok) std::puts("[]");
    return ok;
} catch (...) { return false; }
