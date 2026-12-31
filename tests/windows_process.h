#pragma once
#include "common/win_handle.h"
#include <deque>
#include <vector>
#include <filesystem>
#include <iostream>
#include <fstream>
namespace fs = std::filesystem;
using termole::win::unique_handle;
using std::wstring, std::string, std::to_wstring, std::to_string;

void require(bool ok);
enum class Streams { interactive, output, none };
struct Result { DWORD status; string out,err; };
Result run_command(wstring command,DWORD ms=5000);
string read_pipe(const unique_handle& pipe,DWORD ms=3000,char delimiter=0);
struct Process {
    unique_handle process,in,out,err;
    DWORD pid;

    explicit Process(wstring command,Streams streams=Streams::interactive,
                     DWORD flags=CREATE_NO_WINDOW,const wchar_t* redirect=nullptr);
    Result collect(DWORD ms=5000);
    bool live() const { return WaitForSingleObject(process.get(),0)==WAIT_TIMEOUT; }
    void kill() { require(TerminateProcess(process.get(),1)); }
    ~Process() {
        if (process && live()) {
            TerminateProcess(process.get(),1);
            WaitForSingleObject(process.get(),3000);
        }
    }
    DWORD finish(DWORD ms=5000) {
        DWORD code;
        auto state=WaitForSingleObject(process.get(),ms);
        if (state==WAIT_TIMEOUT) throw std::runtime_error("exit timeout for PID "+to_string(pid));
        require(state==WAIT_OBJECT_0 && GetExitCodeProcess(process.get(),&code));
        return code;
    }
    void send(const string& data) {
        DWORD n;
        require(WriteFile(in.get(),data.data(),DWORD(data.size()),&n,nullptr) && n==data.size());
        in.reset();
    }
};
