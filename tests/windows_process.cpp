#include "windows_process.h"

void require(bool ok) {
    if (!ok) throw std::system_error(GetLastError(),std::system_category());
}

// Only the child end is inheritable. Older clients must not keep a pipe alive.
static unique_handle pipe_end(unique_handle& parent, bool input=false) {
    HANDLE r,w;
    require(CreatePipe(&r,&w,nullptr,131072));
    parent.reset(input?w:r);
    unique_handle child(input?r:w);
    require(SetHandleInformation(child.get(),HANDLE_FLAG_INHERIT,HANDLE_FLAG_INHERIT));
    return child;
}


Process::Process(wstring command,Streams streams,DWORD flags,const wchar_t* redirect) {
    SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
    unique_handle nul,i,o,e;
    if (streams!=Streams::interactive) {
        nul.reset(CreateFileW(L"NUL",GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,
                              &sa,OPEN_EXISTING,0,nullptr));
        require(nul.get()!=INVALID_HANDLE_VALUE);
    } else i=pipe_end(in,true);
    if (redirect) {
        o.reset(CreateFileW(redirect,GENERIC_WRITE,0,&sa,CREATE_NEW,0,nullptr));
        require(o.get()!=INVALID_HANDLE_VALUE);
    } else if (streams!=Streams::none) o=pipe_end(out);
    if (streams!=Streams::none) e=pipe_end(err);
    STARTUPINFOW si{sizeof(si)};
    si.dwFlags=STARTF_USESTDHANDLES;
    si.hStdInput=i?i.get():nul.get();
    si.hStdOutput=o?o.get():nul.get();
    si.hStdError=e?e.get():nul.get();
    PROCESS_INFORMATION pi{};
    require(CreateProcessW(nullptr,command.data(),nullptr,nullptr,TRUE,flags,
                           nullptr,nullptr,&si,&pi));
    process.reset(pi.hProcess);
    CloseHandle(pi.hThread);
    pid=pi.dwProcessId;
}

// One chunk per stream keeps a busy writer from starving the other pipe.
// A descendant can keep a pipe open after the immediate child exits.
static int receive(HANDLE pipe,string& text,bool single=false) {
    DWORD n=0;
    if (!PeekNamedPipe(pipe,nullptr,0,nullptr,&n,nullptr)) {
        require(GetLastError()==ERROR_BROKEN_PIPE);
        return -1;
    }
    if (!n) return 0;
    char bytes[8192];
    require(ReadFile(pipe,bytes,single?1:sizeof bytes,&n,nullptr));
    text.append(bytes,n);
    return int(n);
}

string read_pipe(const unique_handle& pipe,DWORD ms,char delimiter) {
    const auto end=GetTickCount64()+ms;
    string text;
    while (GetTickCount64()<end) {
        int n=receive(pipe.get(),text,delimiter!=0);
        if (n<0) {
            if (delimiter) throw std::runtime_error("EOF before delimiter");
            return text;
        }
        if (!n) Sleep(5);
        else if (delimiter && text.back()==delimiter) return text;
    }
    throw std::runtime_error("pipe timeout: "+text.substr(0,100));
}

Result run_command(wstring command,DWORD ms) {
    return Process(std::move(command),Streams::output).collect(ms);
}

Result Process::collect(DWORD ms) {
    in.reset();
    Result result{};
    const auto end=GetTickCount64()+ms;
    while (out || err) {
        if (GetTickCount64()>=end)
            throw std::runtime_error("output timeout for PID "+to_string(pid)+
                (live() ? " still running" : " exited with open pipes")+" stderr "+result.err.substr(0,512));
        int a=out?receive(out.get(),result.out):-1;
        int b=err?receive(err.get(),result.err):-1;
        if (a<0) out.reset();
        if (b<0) err.reset();
        if (a<=0 && b<=0 && (out || err)) Sleep(1);
    }
    auto now=GetTickCount64();
    result.status=finish(now<end?DWORD(end-now):0);
    return result;
}
