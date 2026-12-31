#pragma once
#include "../isolated_process.h"

using Hosted=IsolatedProcess;
int child();
int visual(uint32_t pid,const char* title);
HWND ready(DWORD pid,const string& title,int key=0,bool identity=false,int timeout=4000);
bool applet(DWORD pid,int x,int y);
int geometry(DWORD pid,const char* title,std::string_view mode);
extern wstring app, self;
wstring env(const wchar_t* name);
void wait_file(const char* path);
constexpr auto uri="https://example.invalid/中文?a=1&b=%20#xyz";
// One manual-reset event per test process also releases late PTY children.
struct Release {
    wstring name=L"Local\\termen-release-"+to_wstring(GetCurrentProcessId());
    unique_handle event{CreateEventW(nullptr,TRUE,FALSE,name.c_str())};
    Release() { require(event.get() && GetLastError()!=ERROR_ALREADY_EXISTS); }
    void signal() { require(SetEvent(event.get())); }
};
struct Server : Process {
    Server():Process(app+L" --server --print-pid=1") {
        if (read_pipe(out)!=to_string(pid)+"\n" || !live()) throw std::runtime_error("server not ready");
    }
    wstring client() const { return app+L" --client "+to_wstring(pid); }
};
