#include "ipc/hosted.h"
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
using Text=std::basic_string<share_char>;
using TextView=std::basic_string_view<share_char>;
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
bool validate_window(std::vector<Text>& args,bool& pipe,bool& errors,size_t& detach,size_t& forward,bool& external_pipe,bool resolve,bool local)
{
    bool hold=false;
    auto path=[&](Text& value) {
        if (value.empty()) return false;
        if (resolve) value=std::filesystem::absolute(value).native();
        return std::filesystem::path(value).is_absolute();
    };
    for (size_t i=1;i<args.size();++i) {
        const auto& arg=args[i];
        if (arg==ARG("--hold") || arg==ARG("-H")) {
            if (pipe) return false;
            hold=true;
        } else if (arg==ARG("--pipe")) {
            if (pipe || hold) return false;
            pipe=true;
        } else if (arg==ARG("--stderr")) {
            if (errors) return false;
            errors=true;
        }
        else if (arg==ARG("--borderless") || arg==ARG("-L") || arg==ARG("--login-shell") ||
                 arg==ARG("-m") || arg==ARG("--maximized") ||
                 arg==ARG("-F") || arg==ARG("--fullscreen")) continue;
        else if (arg==ARG("-E") || arg==ARG("--client-environment")) {
            if (forward) return false;
            forward=i;
        }
        else if (arg==ARG("-N") || arg==ARG("--no-wait")) {
            if (detach) return false;
            detach=i;
        }
        else if (arg==ARG("--") || arg==ARG("-e")) {
            external_pipe=pipe;
            return (!errors || pipe) && (!pipe || !detach) && i+1<args.size() && !args[i+1].empty();
        }
        else if (arg==ARG("-D") || arg==ARG("--working-directory") ||
                 arg==ARG("-c") || arg==ARG("--config") || arg==ARG("--script")) {
            if (++i==args.size() || !path(args[i])) return false;
        }
        else if (arg.starts_with(ARG("--working-directory=")) || arg.starts_with(ARG("--config="))) {
            const auto start=arg.find('=')+1;
            Text value=arg.substr(start);
            if (!path(value)) return false;
            if (resolve) args[i].replace(start,Text::npos,value);
        }
        else if (arg==ARG("-l") || arg==ARG("--log-colorize") ||
                 arg==ARG("-lauto") || arg==ARG("--log-colorize=auto")) {
            if (resolve) args[i]=app_log_auto_color() ? ARG("-lalways") : ARG("-lnever");
        }
        else if (arg==ARG("-lalways") || arg==ARG("-lnever") ||
                 arg==ARG("--log-colorize=always") || arg==ARG("--log-colorize=never")) continue;
        else if (arg==ARG("-d") || arg==ARG("--log-level")) ++i;
        else if (arg.starts_with(ARG("-d")) || arg.starts_with(ARG("--log-level="))) continue;
        else if (arg==ARG("--env") || arg==ARG("-t") || arg==ARG("--term") || arg==ARG("-o") || arg==ARG("--override")) ++i;
        else if (arg.starts_with(ARG("--override=")) || arg.starts_with(ARG("--term="))) continue;
        else if (arg==ARG("-a") || arg==ARG("--app-id") || arg==ARG("--class") ||
                 arg==ARG("-T") || arg==ARG("--title") || arg==ARG("-W") || arg==ARG("-w") ||
                 arg==ARG("--window-size-chars") || arg==ARG("--window-size-pixels")) ++i;
        else if (arg.starts_with(ARG("--app-id=")) || arg.starts_with(ARG("--class=")) ||
                 arg.starts_with(ARG("--window-size-chars=")) ||
                 arg.starts_with(ARG("--window-size-pixels="))) continue;
        else if (!arg.empty() && arg.front()!='-' && arg!=ARG("cli")) {
            external_pipe=pipe;
            return (!errors || pipe) && (!pipe || !detach);
        }
        else if (!hold && !detach && !forward && arg==ARG("--js") && i+1<args.size() && !args[i+1].empty() &&
                 (i+2==args.size() || args[i+2]==ARG("--")) && (!errors || pipe)) return path(args[i+1]);
        else return false;
    }
    return local && detach && !pipe && !errors;
}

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
    std::vector<Text> args{ARG("termole")};
    while (offset<data.size()) {
        if (args.size()>=4096) return;
        args.emplace_back(data.data()+offset);
        offset+=args.back().size()+1;
    }
    bool pipe=false,errors=false,external_pipe=false;
    size_t detach=0,forward=0;
    if (!validate_window(args,pipe,errors,detach,forward,external_pipe,false,self_client(peer)) ||
        snapshot!=(forward!=0)) return;
    for (auto i : {std::max(detach,forward),std::min(detach,forward)})
        if (i) args.erase(args.begin()+i);
    platform::ScopedClientEnvironment scope(base);
    std::vector<share_char*> argv;
    for (auto& arg:args) argv.push_back(arg.data());
    argv.push_back(nullptr);
    Channel channel{peer,stopping};
    if (external_pipe && !channel.streams.acquire(peer,errors ? 3 : 2)) return;
    const hosted_io io{&channel,Channel::read,Channel::write,Channel::alive,
                       detach ? Channel::detach_ready : nullptr,
                       external_pipe ? channel.streams.handles : nullptr,Channel::inherited,directory};
    app_log_route(Channel::log,&channel);
    int status=entry(static_cast<int>(args.size()),argv.data(),&io);
    app_log_route(nullptr,nullptr);
    if (channel.detached || channel.failed) return;
    if (detach && !status) status=1; // No window reached readiness.
    uint8_t bytes[4];
    termole_ipc_store_u32(bytes,static_cast<uint32_t>(status));
    if (channel.failed || !send_frame(peer,result,bytes,4)) return;
    termole_ipc_header ack{};
    if (receive(peer,ack) && ack.type==input) {
        std::array<uint8_t,chunk> rest{};
        if (read_bytes(peer,{rest.data(),ack.size})) receive(peer,ack);
    }
}

int launch(int argc,share_char **argv,bool local=false)
{
    // Report only local argument errors. A launched child may also exit with 2.
    auto invalid=[local]() {
        if (!local) std::fputs("Usage: termole --client PID [-N|--no-wait] [-H|--pipe [--stderr]] [-E|--client-environment] [OPTIONS] -- PROGRAM [ARGS...]\n",stderr);
        return 2;
    };
    if (argc<2) return invalid();
    uint32_t pid=0;
    for (auto c:Text(argv[0])) {
        if (c<'0' || c>'9' || pid>(UINT32_MAX-(c-'0'))/10) return invalid();
        pid=pid*10+c-'0';
    }
    std::vector<Text> args(argv,argv+argc);
    bool pipe=false,errors=false,external_pipe=false;
    size_t detach=0,forward=0;
    if (!pid || argc>4096 || !validate_window(args,pipe,errors,detach,forward,external_pipe,true,local)) return invalid();
    Text payload;
    if (forward) {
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
    // The server has a different stderr and may have a different NO_COLOR.
    // Prefix the default before explicit flags so the last option wins.
    if (app_log_auto_color()) {
        payload+=ARG("-lalways");
        payload.push_back(0);
    }
    for (int i=1;i<argc;i++) {
        payload+=args[i];
        payload.push_back(0);
        if (payload.size()>max_request/sizeof(share_char)) return 2;
    }
    std::string error;
    auto peer=connect_local(host_endpoint(pid),error);
    if (peer==invalid_handle) return 1;
    struct Owner { LocalHandle peer; ~Owner(){close_local(peer);} } owner{peer};
    if (!expected_peer(peer,pid) ||
        !send_frame(peer,open_window,payload.data(),payload.size()*sizeof(share_char))) return 1;
    if (external_pipe) return relay_streams(peer,errors ? 3 : 2,
        [](LocalHandle handle) { return relay(handle,false,false,true); });
    return relay(peer,pipe,errors);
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
#ifdef _WIN32
    std::vector<Text> args{std::to_wstring(self_pid()),L"-N"};
#else
    std::vector<Text> args{std::to_string(self_pid()),"-N"};
#endif
    args.insert(args.end(),argv,argv+argc);
    pending.emplace_back(std::async(std::launch::async,[args=std::move(args)]() mutable {
        std::vector<share_char*> raw;
        for (auto& arg:args) raw.push_back(arg.data());
        return launch(static_cast<int>(raw.size()),raw.data(),true);
    }));
    return true;
} catch (...) { return false; }

int server_client(int argc,share_char **argv)
try {
    return termole::ipc::launch(argc,argv);
} catch (...) { return 1; }
