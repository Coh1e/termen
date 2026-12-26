#include "ipc/hosted_streams.h"
#include <array>
#include <cstring>
#ifdef _WIN32
#include "common/win.h"
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace termole::ipc {
#ifdef _WIN32
namespace {
// Console handles belong to the outer console and cannot be inherited by
// another ConPTY. Only those streams need forwarding in the client.
struct ConsoleForwarder {
    HANDLE console=nullptr;
    bool input=false;
    win::unique_handle child,local,thread;
    std::atomic_bool stopping=false;

    static DWORD WINAPI pump(void *context) {
        auto& self=*static_cast<ConsoleForwarder*>(context);
        HANDLE source=self.input ? self.console : self.local.get();
        HANDLE target=self.input ? self.local.get() : self.console;
        char buffer[8192];
        DWORD n=0;
        while (!self.stopping && ReadFile(source,buffer,sizeof buffer,&n,nullptr) && n) {
            if (self.input && buffer[0]==26) break;
            for (DWORD offset=0;offset<n;) {
                DWORD written=0;
                if (self.stopping || !WriteFile(target,buffer+offset,n-offset,&written,nullptr) ||
                    !written) { self.local.reset(); return 1; }
                offset+=written;
            }
        }
        self.local.reset();
        return 0;
    }

    HANDLE prepare(HANDLE stream,bool reading) {
        DWORD mode=0;
        if (!GetConsoleMode(stream,&mode)) return stream;
        console=stream;
        input=reading;
        HANDLE r,w;
        if (!CreatePipe(&r,&w,nullptr,65536)) return nullptr;
        child.reset(input ? r : w);
        local.reset(input ? w : r);
        return child.get();
    }

    bool start() {
        if (!console) return true;
        child.reset();
        thread.reset(CreateThread(nullptr,0,pump,this,0,nullptr));
        return thread!=nullptr;
    }

    ~ConsoleForwarder() {
        if (!thread) return;
        if (!input && WaitForSingleObject(thread.get(),3000)==WAIT_OBJECT_0) return;
        stopping=true;
        while (WaitForSingleObject(thread.get(),0)==WAIT_TIMEOUT) {
            CancelSynchronousIo(thread.get());
            WaitForSingleObject(thread.get(),10);
        }
    }
};
}

int relay_streams(LocalHandle peer, unsigned count, int (*wait)(LocalHandle))
{
    ConsoleForwarder streams[3];
    const DWORD ids[]={STD_INPUT_HANDLE,STD_OUTPUT_HANDLE,STD_ERROR_HANDLE};
    std::array<uint64_t,3> values{};
    for (unsigned i=0;i<count;++i) {
        auto h=streams[i].prepare(GetStdHandle(ids[i]),i==0);
        if (!h || h==INVALID_HANDLE_VALUE) return 1;
        values[i]=reinterpret_cast<uintptr_t>(h);
    }
    uint8_t ack=0;
    if (!send_bytes(peer,{reinterpret_cast<const uint8_t*>(values.data()),sizeof values}) ||
        !read_bytes(peer,{&ack,1}) || ack!='S') return 1;
    for (unsigned i=0;i<count;++i) if (!streams[i].start()) return 1;
    return wait(peer);
}

bool HostedStreams::acquire(LocalHandle peer, unsigned count)
{
    std::array<uint64_t,3> values{};
    ULONG pid=0;
    if (!read_bytes(peer,{reinterpret_cast<uint8_t*>(values.data()),sizeof values}) ||
        !GetNamedPipeClientProcessId(peer,&pid)) return false;
    win::unique_handle source(OpenProcess(PROCESS_DUP_HANDLE,FALSE,pid));
    if (!source) return false;
    for (unsigned i=0;i<count;++i) {
        if (!values[i] || values[i]>UINTPTR_MAX || static_cast<intptr_t>(values[i])<0 ||
            !DuplicateHandle(source.get(),reinterpret_cast<HANDLE>(values[i]),GetCurrentProcess(),
                             &handles[i],0,FALSE,DUPLICATE_SAME_ACCESS)) return false;
        if (GetFileType(handles[i])==FILE_TYPE_UNKNOWN) return false;
    }
    const uint8_t ack='S';
    return send_bytes(peer,{&ack,1});
}

void HostedStreams::close()
{
    for (auto& h:handles) if (h) { CloseHandle(h); h=nullptr; }
}
#else
struct Rights {
    char marker='S';
    iovec part{&marker,1};
    alignas(cmsghdr) unsigned char control[CMSG_SPACE(3*sizeof(int))]{};
    msghdr message{};
    Rights() {
        message.msg_iov=&part;
        message.msg_iovlen=1;
        message.msg_control=control;
        message.msg_controllen=sizeof control;
    }
};

int relay_streams(LocalHandle peer, unsigned count, int (*wait)(LocalHandle))
{
    Rights packet;
    const int streams[]={STDIN_FILENO,STDOUT_FILENO,STDERR_FILENO};
    auto& msg=packet.message;
    msg.msg_controllen=CMSG_SPACE(count*sizeof(int));
    auto h=CMSG_FIRSTHDR(&msg);
    h->cmsg_level=SOL_SOCKET;
    h->cmsg_type=SCM_RIGHTS;
    h->cmsg_len=CMSG_LEN(count*sizeof(int));
    std::memcpy(CMSG_DATA(h),streams,count*sizeof(int));
    ssize_t n;
    do { n=sendmsg(peer,&msg,0); } while (n<0 && errno==EINTR);
    return n==1 ? wait(peer) : 1;
}

bool HostedStreams::acquire(LocalHandle peer, unsigned count)
{
    Rights packet;
    auto& msg=packet.message;
    ssize_t n;
#ifdef __linux__
    constexpr int flags=MSG_CMSG_CLOEXEC;
#else
    constexpr int flags=0;
#endif
    do { n=recvmsg(peer,&msg,flags); } while (n<0 && errno==EINTR);
    if (n!=1) return false;
    unsigned received=0;
    bool valid=packet.marker=='S' && !(msg.msg_flags&MSG_CTRUNC);
    for (auto h=CMSG_FIRSTHDR(&msg);h;h=CMSG_NXTHDR(&msg,h)) {
        if (h->cmsg_level!=SOL_SOCKET || h->cmsg_type!=SCM_RIGHTS) continue;
        for (size_t i=0;i+sizeof(int)<=h->cmsg_len-CMSG_LEN(0);i+=sizeof(int)) {
            int fd;
            std::memcpy(&fd,CMSG_DATA(h)+i,sizeof fd);
            // PID publication may have closed stdout. Avoid dup2 collisions.
            if (fd<3 || !flags) {
                int moved=fcntl(fd,F_DUPFD_CLOEXEC,3);
                ::close(fd);
                fd=moved;
            }
            if (fd<0) valid=false;
            else if (received<count) handles[received++]=fd;
            else { ::close(fd); valid=false; }
        }
    }
    return valid && received==count;
}

void HostedStreams::close()
{
    for (auto& fd:handles) if (fd>=0) { ::close(fd); fd=-1; }
}
#endif
}
