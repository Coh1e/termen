#ifdef _WIN32
#include "session/session.h"
#else
#include "platform/posix_session.h"
#include <unistd.h>
#endif
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>
#include <utility>

namespace fs=std::filesystem;
using namespace std::chrono_literals;

static bool until(auto predicate)
{
    auto deadline=std::chrono::steady_clock::now()+12s;
    do {
        if (predicate()) return true;
        std::this_thread::sleep_for(30ms);
    } while (std::chrono::steady_clock::now()<deadline);
    return false;
}

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#expr); return 1; } } while (0)
#ifdef _WIN32
int wmain(int argc,wchar_t **argv)
#else
int main(int argc,char **argv)
#endif
{
    if (argc!=4) return 2;
    const fs::path exe=fs::absolute(argv[1]);
    bool nvim=fs::path(argv[2])=="nvim",shell=fs::path(argv[3])=="shell";
    const auto prefix="termole-edit-"+std::to_string(
#ifdef _WIN32
        GetCurrentProcessId()
#else
        getpid()
#endif
    );
    // A previous editor may have held a file open during cleanup. Never reuse
    // its directory when the OS recycles a process ID.
    fs::path dir;
    for (unsigned attempt=0;attempt<100;++attempt) {
        auto candidate=fs::temp_directory_path()/(prefix+"-"+std::to_string(attempt));
        if (fs::create_directory(candidate)) {
            dir=std::move(candidate);
            break;
        }
    }
    CHECK(!dir.empty());
    struct Cleanup {
        fs::path path;
        ~Cleanup() { std::error_code ec; fs::remove_all(path,ec); }
    } cleanup{dir};
    const bool git=fs::path(argv[2])=="lazygit";
    const auto work=dir/"project";
    CHECK(fs::create_directory(work));
    const auto file=work/"edit.txt";
    if (git) {
        // Never redirect the fixture's Git operations into a calling repository.
        CHECK(!std::getenv("GIT_DIR") && !std::getenv("GIT_WORK_TREE") &&
              !std::getenv("GIT_INDEX_FILE") && !std::getenv("GIT_COMMON_DIR"));
        std::ofstream config(dir/"lazygit.yml");
        CHECK(config<<"disableStartupPopups: true\nupdate:\n  method: never\n");
    }
    const std::string original="initial\r\n";
    const std::string inserted=shell ? "HELLO-SHELL中文" : "HELLO-T18中文";
    { std::ofstream out(file,std::ios::binary); CHECK(out<<original); }
#ifdef _WIN32
    termole::SessionOptions opts;
    opts.program=shell ? L"cmd.exe" : exe.wstring();
    if (shell) opts.arguments={L"/d",L"/q"};
    else {
        if (nvim) opts.arguments={L"-u",L"NONE",L"-n",L"-i",L"NONE"};
        if (!git) opts.arguments.push_back(L"edit.txt");
    }
    opts.working_directory=work.wstring();
    opts.environment={L"HOME="+dir.wstring(),L"APPDATA="+dir.wstring(),L"LOCALAPPDATA="+dir.wstring(),
                      L"XDG_CONFIG_HOME="+dir.wstring(),L"TERMOLE_EDITOR="+exe.wstring(),L"PROMPT=EDIT$G"};
    opts.columns=git ? 120 : 100;
    opts.rows=git ? 35 : 30;
    opts.environment.insert(opts.environment.end(),{L"XDG_STATE_HOME="+dir.wstring(),L"XDG_CACHE_HOME="+dir.wstring(),
        L"XDG_DATA_HOME="+dir.wstring(),L"TERM=xterm-256color"});
    if (git) {
        opts.environment.insert(opts.environment.end(),{L"LG_CONFIG_FILE="+(dir/"lazygit.yml").wstring(),
            L"GIT_CONFIG_NOSYSTEM=1",L"GIT_CONFIG_GLOBAL=NUL"});
        auto setup=opts;
        setup.program=L"cmd.exe";
        setup.arguments={L"/d",L"/q",L"/c",L"git init -q && git add edit.txt && git -c user.name=Test -c user.email=test@example.invalid commit -qm initial"};
        auto init=termole::NativeSession::create(setup);
        CHECK(init && until([&]{return !(*init)->running();}) && (*init)->exit_code().value_or(-1)==0);
        std::ofstream out(file,std::ios::binary|std::ios::app);
        CHECK(out<<"REVIEW-T19\r\n");
    }
    auto result=termole::NativeSession::create(opts);
    CHECK(result);
    auto session=*result;
    auto text=[&]{return session->screen_text();};
    auto send=[&](std::string_view bytes){return session->write(bytes).has_value();};
    auto resize=[&]{return session->resize(git ? 100 : 80,git ? 30 : 20).has_value();};
    std::string command="\"%TERMOLE_EDITOR%\"";
#else
    termole::platform::PosixSessionOptions opts;
    opts.working_directory=work.string();
    opts.columns=git ? 120 : 100;
    opts.rows=git ? 35 : 30;
    for (auto var : {"HOME","XDG_CONFIG_HOME","XDG_CACHE_HOME","XDG_STATE_HOME","XDG_DATA_HOME"})
        CHECK(!setenv(var,dir.c_str(),1));
    CHECK(!setenv("TERM","xterm-256color",1) && !setenv("LC_ALL","C.UTF-8",1));
    CHECK(!setenv("PS1","EDIT>",1) && !setenv("TERMOLE_EDITOR",exe.c_str(),1));
    if (shell) opts.arguments={"/bin/sh","-i"};
    else {
        opts.arguments={exe.string()};
        if (nvim) opts.arguments.insert(opts.arguments.end(),{"-u","NONE","-n","-i","NONE"});
        if (!git) opts.arguments.push_back("edit.txt");
    }
    std::string error;
    if (git) {
        CHECK(!setenv("GIT_CONFIG_NOSYSTEM","1",1) && !setenv("GIT_CONFIG_GLOBAL","/dev/null",1));
        CHECK(!setenv("LG_CONFIG_FILE",(dir/"lazygit.yml").c_str(),1));
        auto setup=opts;
        setup.arguments={"/bin/sh","-c","git init -q && git add edit.txt && git -c user.name=Test -c user.email=test@example.invalid commit -qm initial"};
        auto init=termole::platform::PosixSession::create(setup,error);
        CHECK(init && until([&]{return !init->running();}) && init->wait()==0);
        std::ofstream out(file,std::ios::binary|std::ios::app);
        CHECK(out<<"REVIEW-T19\r\n");
    }
    auto session=termole::platform::PosixSession::create(opts,error);
    CHECK(session);
    auto text=[&]{return session->text();};
    auto send=[&](std::string_view bytes){return session->write(bytes,error);};
    auto resize=[&]{return session->resize(git ? 100 : 80,git ? 30 : 20,error);};
    std::string command="\"$TERMOLE_EDITOR\"";
#endif
    auto has=[&](const std::string& value){return text().find(value)!=std::string::npos;};
    if (shell) {
        CHECK(until([&]{return has("EDIT>");}));
        if (nvim) command+=" -u NONE -n -i NONE";
        CHECK(send(command+(git ? "\r" : " edit.txt\r")));
    }
    auto visible=[&](const std::string& value) {
        if (until([&]{return has(value);})) return true;
        std::fprintf(stderr,"waiting for %s, screen: %.500s\n",value.c_str(),text().c_str());
        return false;
    };
    if (git) {
        CHECK(visible("edit.txt"));
        CHECK(send("2") && visible("REVIEW-T19"));
        CHECK(send("\033"));
        // Keep Escape distinct from Alt+q in applications that wait for a
        // trailing byte before resolving a standalone Escape.
        std::this_thread::sleep_for(300ms);
        auto before=session->frame_after(0);
        CHECK(before && resize());
        CHECK(until([&]{
            auto frame=session->frame_after(0);
            return frame && frame->output_serial>before->output_serial && frame->columns==100 && frame->rows==30 && has("REVIEW-T19");
        }));
        CHECK(send("q"));
    } else {
        CHECK(visible("initial"));
        CHECK(send("i"+inserted) && visible(inserted+"initial"));
        auto before=session->frame_after(0);
        CHECK(before && resize());
        CHECK(until([&]{
            auto frame=session->frame_after(0);
            return frame && frame->output_serial>before->output_serial && frame->columns==80 && frame->rows==20 && has(inserted+"initial");
        }));
        CHECK(send("\033"));
        std::this_thread::sleep_for(250ms);
        CHECK(send(":wq\r"));
    }
    if (shell) {
        CHECK(until([&]{
            const auto screen=text();
            return !session->modes().alternate_screen && screen.ends_with("EDIT>") &&
                   screen.find("EDIT>")!=screen.rfind("EDIT>");
        }));
#ifdef _WIN32
        CHECK(send("echo RETURN=%errorlevel%\r") && visible("RETURN=0"));
#else
        CHECK(send("echo RETURN=$?\r") && visible("RETURN=0"));
#endif
        CHECK(!session->modes().mouse_tracking);
        auto frame=session->frame_after(0);
        CHECK(frame && frame->cursor_visible);
        CHECK(send("exit\r"));
    }
    CHECK(until([&]{return !session->running();}));
#ifdef _WIN32
    CHECK(session->exit_code().value_or(-1)==0);
#else
    CHECK(session->wait()==0);
#endif
    std::ifstream in(file,std::ios::binary);
    std::string contents{std::istreambuf_iterator<char>(in),{}};
    CHECK(contents==(git ? original+"REVIEW-T19\r\n" : inserted+original));
    return 0;
}
