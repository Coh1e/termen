#include "ipc/hosted.h"
#include "cli/usage.h"
#include "cli/parser.h"
#include "common/diagnostic.h"
#include "ipc/hosted_streams.h"
#include "platform/terminal_environment.h"
#include "ipc/session_protocol.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <future>
#include <thread>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#include "common/win_pipe_caller.h"
#include <fcntl.h>
#include <io.h>
#else
#include <poll.h>
#include <unistd.h>
#ifdef __APPLE__
#include <crt_externs.h>
#define environ (*_NSGetEnviron())
#endif
#endif

namespace termole::ipc {
namespace {
using Text=NativeText;
using TextView=NativeView;
using Header=std::array<uint8_t,TERMOLE_IPC_HEADER_SIZE>;
constexpr size_t chunk=16384, max_request=1024*1024;
enum : uint8_t { input=0x34, output, diagnostic, credit, result, log_message };

bool send_frame(LocalHandle peer,uint8_t type,const void *data=nullptr,size_t size=0)
{
    Header h{};
    termole_ipc_write_header(h.data(),{static_cast<uint32_t>(size),type,TERMOLE_IPC_VERSION});
    return send_bytes(peer,h) && (!size || send_bytes(peer,{static_cast<const uint8_t*>(data),size}));
}

bool receive(LocalHandle peer,termole_ipc_header& frame)
{
    Header h{};
    return read_bytes(peer,h) && termole_ipc_read_header(h.data(),&frame) &&
           frame.version==TERMOLE_IPC_VERSION && frame.size<=chunk;
}

// Return -1 for disconnect, 0 for idle, 1 when the next frame is readable.
int available(LocalHandle peer)
{
#ifdef _WIN32
    DWORD bytes=0;
    return PeekNamedPipe(peer,nullptr,0,nullptr,&bytes,nullptr) ? (bytes ? 1 : 0) : -1;
#else
    pollfd p{peer,POLLIN,0};
    int n=poll(&p,1,0);
    if (n<0) return errno==EINTR ? 0 : -1;
    if (!n) return 0;
    return (p.revents&(POLLERR|POLLNVAL|POLLHUP)) ? -1 : 1;
#endif
}

struct Channel {
    LocalHandle peer;
    const std::atomic_bool& stopping;
    HostedStreams streams{};
    static void inherited(void *ctx) { static_cast<Channel*>(ctx)->streams.close(); }
    bool failed=false, detached=false;
    static void detach_ready(void *ctx) {
        auto& c=*static_cast<Channel*>(ctx);
        const uint8_t ok[4]={};
        termole_ipc_header ack{};
        c.detached=!c.stopping && send_frame(c.peer,result,ok,sizeof ok) &&
                   receive(c.peer,ack) && ack.type==TERMOLE_IPC_OK && !ack.size;
        c.failed=!c.detached;
    }
    static bool alive(void *ctx) {
        auto& c=*static_cast<Channel*>(ctx);
        return !c.failed && !c.stopping && (c.detached || available(c.peer)>=0);
    }
    static int read(void *ctx,char *dst,size_t capacity) {
        auto& c=*static_cast<Channel*>(ctx);
        if (c.failed || available(c.peer)!=1) return -1;
        termole_ipc_header frame{};
        if (!receive(c.peer,frame) || frame.type!=input || frame.size>capacity ||
            (frame.size && (!read_bytes(c.peer,{reinterpret_cast<uint8_t*>(dst),frame.size}) ||
                            !send_frame(c.peer,credit)))) {
            c.failed=true;
            return -1;
        }
        return static_cast<int>(frame.size);
    }
    static void log(void *ctx,const char *data,size_t size) {
        auto& c=*static_cast<Channel*>(ctx);
        while (size && !c.failed && !c.detached) {
            size_t n=std::min(size,chunk);
            if (!send_frame(c.peer,log_message,data,n)) c.failed=true;
            size-=n;
            data+=n;
        }
    }
    static bool write(void *ctx,bool error,const char *data,size_t size) {
        auto& c=*static_cast<Channel*>(ctx);
        while (size && !c.failed) {
            size_t n=std::min(size,chunk);
            if (!send_frame(c.peer,error ? diagnostic : output,data,n)) c.failed=true;
            size-=n;
            data+=n;
        }
        return !c.failed;
    }
};

#ifdef _WIN32
#define ARG(x) L##x
#else
#define ARG(x) x
#endif
// Keep the hosted entry separate from process-global CLI actions. Validate
// the entire option prefix on both sides before dispatching a window.
uint32_t self_pid()
{
#ifdef _WIN32
    return GetCurrentProcessId();
#else
    return static_cast<uint32_t>(getpid());
#endif
}

bool self_client(LocalHandle peer)
{
#ifdef _WIN32
    ULONG pid=0;
    return GetNamedPipeClientProcessId(peer,&pid) && pid==self_pid();
#else
    return expected_peer(peer,self_pid());
#endif
}

constexpr TextView client_base_tag=ARG("--client-base=");
// Received tokens are untrusted even when a local client used the same grammar.
// Only the sender resolves relative paths and automatic color against its process.
int read_stdin(uint8_t *buffer)
{
#ifdef _WIN32
    HANDLE h=GetStdHandle(STD_INPUT_HANDLE);
    DWORD n=0,limit=chunk;
    if (GetFileType(h)==FILE_TYPE_CHAR) return 0;
    if (GetFileType(h)==FILE_TYPE_PIPE) {
        if (!PeekNamedPipe(h,nullptr,0,nullptr,&limit,nullptr)) return 0;
        if (!limit) return -1;
    }
    return ReadFile(h,buffer,std::min<DWORD>(limit,chunk),&n,nullptr) ? static_cast<int>(n) : 0;
#else
    if (isatty(STDIN_FILENO)) return 0;
    pollfd p{STDIN_FILENO,POLLIN,0};
    if (poll(&p,1,0)<=0) return -1;
    auto n=read(STDIN_FILENO,buffer,chunk);
    return n<0 && errno!=EINTR && errno!=EAGAIN ? 0 : static_cast<int>(n);
#endif
}

#ifndef _WIN32
// Capture before connecting or passing file descriptors. An idle task can
// outlive the client launcher without ever reading EOF or writing to a pipe.
static const pid_t launcher_pid = getppid();
#endif

int relay(LocalHandle peer,bool pipe,bool errors,bool external=false)
{
#ifdef _WIN32
    struct Caller {
        HANDLE handle;
        ~Caller() { if (handle) CloseHandle(handle); }
    } caller{pipe || external ? win_pipe_caller() : nullptr};
    if ((pipe || external) && !caller.handle) return 1;
    if (pipe) _setmode(_fileno(stdout),_O_BINARY);
    if (errors) _setmode(_fileno(stderr),_O_BINARY);
#endif
    std::array<uint8_t,chunk> buffer{};
    // At most one input chunk outstanding, leaving room for the exit ACK
    // even if the application finishes without consuming stdin.
    bool writable=pipe,eof=false;
    for (;;) {
#ifdef _WIN32
        if (caller.handle && WaitForSingleObject(caller.handle,0)==WAIT_OBJECT_0) return 1;
#else
        if ((pipe || external) && getppid() != launcher_pid) return 1;
#endif
        if (writable && !eof) {
            int n=read_stdin(buffer.data());
            if (n>=0) {
                if (!send_frame(peer,input,buffer.data(),n)) return 1;
                writable=false;
                eof=n==0;
            }
        }
        int state=available(peer);
        if (state<0) return 1;
        if (!state) {
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
            continue;
        }
        termole_ipc_header frame{};
        if (!receive(peer,frame) || !read_bytes(peer,{buffer.data(),frame.size})) return 1;
        if (frame.type==credit && !frame.size) writable=true;
        else if (frame.type==result && frame.size==4) {
            send_frame(peer,TERMOLE_IPC_OK);
            return static_cast<int>(termole_ipc_load_u32(buffer.data()));
        } else {
            if (frame.type!=log_message && !(frame.type==output && pipe) && !(frame.type==diagnostic && errors)) return 1;
#ifdef _WIN32
            if (frame.type==log_message && app_log_pipe_record(buffer.data(),frame.size)) continue;
#endif
            FILE *stream=frame.type==output ? stdout : stderr;
            if (fwrite(buffer.data(),1,frame.size,stream)!=frame.size || fflush(stream)) return 1;
        }
    }
}
}

void run_hosted(LocalHandle peer,uint32_t size,hosted_entry entry,const std::atomic_bool& stopping)
{
    if (!size || size>max_request || size%sizeof(share_char)) return;
    std::vector<share_char> data(size/sizeof(share_char));
    if (!read_bytes(peer,{reinterpret_cast<uint8_t*>(data.data()),size}) || data.back()) return;
    // An empty first field introduces a NUL-delimited environment block.
    // Its empty terminator separates it from argv (which may contain empty strings).
    const bool snapshot=data.front()==0;
    size_t offset=0;
    platform::EnvironmentBase base=nullptr;
#ifndef _WIN32
    std::vector<char*> variables;
#endif
    if (snapshot) {
        ++offset;
        while (offset<data.size() && data[offset]) {
            std::basic_string_view<share_char> item(data.data()+offset);
#ifndef _WIN32
            if (item.front()=='=' || item.find('=',1)==item.npos) return;
            variables.push_back(data.data()+offset);
#endif
            offset+=item.size()+1;
        }
        if (offset>=data.size()) return;
        ++offset;
#ifdef _WIN32
        // An empty snapshot uses the marker and separator as its two NULs.
        // Keep argv outside the bounded block even when its first field is empty.
        const size_t start=offset==2 ? 0 : 1;
        if (!platform::valid_windows_environment({data.data()+start,offset-start})) return;
        base=data.data()+start;
#else
        variables.push_back(nullptr);
        base=variables.data();
#endif
    }
    // Optional private field before the option list. Old clients start
    // directly with a flag. Keep the base alive for the entire window.
    const share_char *directory=nullptr;
    if (offset<data.size() && TextView(data.data()+offset).starts_with(client_base_tag)) {
        directory=data.data()+offset+client_base_tag.size();
        if (!std::filesystem::path(directory).is_absolute()) return;
        offset+=client_base_tag.size()+TextView(directory).size()+1;
    }
    share_char program[]=ARG("termen");
    std::vector<share_char*> argv{program};
    while (offset<data.size()) {
        if (argv.size()>=4096) return;
        argv.push_back(data.data()+offset);
        offset+=TextView(argv.back()).size()+1;
    }
    cli::Request request(argv,self_client(peer) ? cli::Origin::local_client : cli::Origin::client);
    if (!request.valid || request.action || snapshot!=request.forward) return;
    for (const auto& arg:request.forwarded_args())
        if (arg.path && !std::filesystem::path(arg.path).is_absolute()) return;
    platform::ScopedClientEnvironment scope(base);
    argv.push_back(nullptr);
    Channel channel{peer,stopping};
    if (request.external_pipe && !channel.streams.acquire(peer,request.pipe_error ? 3 : 2)) return;
    const hosted_io io{&channel,Channel::read,Channel::write,Channel::alive,
                       request.detach ? Channel::detach_ready : nullptr,
                       request.external_pipe ? channel.streams.handles : nullptr,Channel::inherited,directory,&request};
    app_log_route(Channel::log,&channel);
    int status=entry(static_cast<int>(argv.size()-1),argv.data(),&io);
    app_log_route(nullptr,nullptr);
    if (channel.detached || channel.failed) return;
    if (request.detach && !status) status=1; // No window reached readiness.
    uint8_t bytes[4];
    termole_ipc_store_u32(bytes,static_cast<uint32_t>(status));
    if (channel.failed || !send_frame(peer,result,bytes,4)) return;
    termole_ipc_header ack{};
    if (receive(peer,ack) && ack.type==input) {
        std::array<uint8_t,chunk> rest{};
        if (read_bytes(peer,{rest.data(),ack.size})) receive(peer,ack);
    }
}

bool append_forwarded(cli::Arguments args,const cli::Request& request,Text& output,cli_error& failure)
{
    if (!request.valid || request.action) { failure=request.error; return false; }
    constexpr auto limit=max_request/sizeof(share_char);
    // Use parser offsets so forwarding does not have to parse option prefixes again.
    const auto forwarding=request.forwarded_args();
    const bool color_enabled=app_log_auto_color();
    auto color_flag=[&](bool on) {
        std::string_view flag=on ? "-lalways" : "-lnever";
        output.append(flag.begin(),flag.end());
        output.push_back(0);
    };
    // The server has its own stderr. Explicit options still take precedence.
    if (color_enabled) color_flag(true);
    auto next=forwarding.begin();
    for (size_t i=1;i<args.size();++i) {
        if (i==request.client_index) { ++i; continue; }
        if (next==forwarding.end() || next->index!=i) {
            output+=args[i];
            output.push_back(0);
        } else if (!next->path) {
            color_flag(color_enabled);
            ++next;
        } else {
            std::error_code ec;
            auto absolute=std::filesystem::absolute(next->path,ec);
            if (ec || !absolute.is_absolute()) {
                failure={"invalid path for",args[i]};
                return false;
            }
            output.append(args[i],next->offset);
            output+=absolute.native();
            output.push_back(0);
            ++next;
        }
        if (output.size()>limit) return false;
    }
    return output.size()<=limit;
}

int launch(cli::Arguments args,const cli::Request& request,bool local)
{
    const auto pid=local ? self_pid() : request.pid;
    if (args.size()>(local ? 4096u : 4098u))
        return local ? 2 : usage_error(" --client","too many arguments",nullptr);
    Text payload;
    if (request.forward) {
        payload.push_back(0);
#ifdef _WIN32
        auto raw=GetEnvironmentStringsW();
        if (!raw) return 1;
        struct Guard { wchar_t* p; ~Guard(){ FreeEnvironmentStringsW(p); } } guard{raw};
        for (auto p=raw;*p;) {
            size_t n=wcslen(p)+1;
            payload.append(p,n);
            p+=n;
            if (payload.size()>max_request/sizeof(share_char)) return 2;
        }
#else
        for (auto p=environ;p && *p;++p) {
            payload+=*p;
            payload.push_back(0);
            if (payload.size()>max_request) return 2;
        }
#endif
        payload.push_back(0);
    }
    payload+=client_base_tag;
    payload+=std::filesystem::current_path().native();
    payload.push_back(0);
    cli_error error{};
    if (!append_forwarded(args,request,payload,error))
        return local || !error.argument ? 2 : report_cli_error(" --client",error);
    std::string connection_error;
    auto peer=connect_local(host_endpoint(pid),connection_error);
    if (peer==invalid_handle) {
        if (local) return 1;
        auto reason="cannot connect to server process "+std::to_string(pid);
        if (!connection_error.empty()) reason+=": "+connection_error;
        return report_cli_error(nullptr,{reason.c_str(),nullptr});
    }
    struct Owner { LocalHandle peer; ~Owner(){close_local(peer);} } owner{peer};
    if (!expected_peer(peer,pid) ||
        !send_frame(peer,open_window,payload.data(),payload.size()*sizeof(share_char))) return 1;
    if (request.external_pipe) return relay_streams(peer,request.pipe_error ? 3 : 2,
        [](LocalHandle handle) { return relay(handle,false,false,true); });
    return relay(peer,request.pipe_io,request.pipe_error);
}
}

// Keep the launcher alive until readiness without blocking the window pump.
// Each window thread joins its own pending launches on exit.
bool server_spawn(int argc,const share_char **argv)
try {
    using namespace termole::ipc;
    static thread_local std::vector<std::future<int>> pending;
    std::erase_if(pending,[](auto& task) {
        return task.wait_for(std::chrono::seconds(0))==std::future_status::ready;
    });
    if (pending.size()>=32) return false;
    std::vector<Text> args{ARG("termen"),ARG("-N")};
    args.insert(args.end(),argv,argv+argc);
    pending.emplace_back(std::async(std::launch::async,[args=std::move(args)]() mutable {
        std::vector<share_char*> raw;
        for (auto& arg:args) raw.push_back(arg.data());
        termole::cli::Request request(raw,termole::cli::Origin::local_client);
        return launch(raw,request,true);
    }));
    return true;
} catch (...) { return false; }

int server_client(int argc,share_char **argv,const cli_request *request)
try {
    if (!request || !request->client_index || request->client_index+1>=static_cast<size_t>(argc)) return 2;
    return termole::ipc::launch({argv,static_cast<size_t>(argc)},static_cast<const termole::cli::Request&>(*request),false);
} catch (...) { return 1; }
