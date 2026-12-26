#include "platform/pty.h"
#include "platform/terminal_environment.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#ifdef _WIN32
#include <windows.h>
#endif

using namespace termole::platform;
namespace fs=std::filesystem;

static bool equals(const char *key,const char *expected)
{
    const char *value=std::getenv(key);
    return expected ? value && std::string_view(value)==expected : !value;
}

static int child(bool second)
{
    if (!equals("TERM","outer")) return 10;
    if (!equals("COLORTERM",second ? "custom" : "truecolor")) return 11;
    if (!equals("TERM_PROGRAM",second ? "configured" : nullptr)) return 12;
    if (!equals("WT_SESSION",nullptr) || !equals("KITTY_WINDOW_ID",nullptr) ||
        !equals("WEZTERM_PANE",nullptr)) return 13;
#ifdef _WIN32
    wchar_t value[128];
    if (!GetEnvironmentVariableW(L"TERMOLE_TEST_64C87B",value,128) ||
        wcscmp(value,second ? L"second=2" : L"first中文")) return 14;
    SetLastError(ERROR_SUCCESS);
    if (GetEnvironmentVariableW(L"TERMOLE_EMPTY",value,128) || GetLastError()==ERROR_ENVVAR_NOT_FOUND ||
        !GetEnvironmentVariableW(L"SystemRoot",value,128)) return 15;
    const auto *pwd=_wgetenv(L"PWD");
#else
    if (!equals("TERMOLE_TEST_64C87B",second ? "second=2" : "first中文") ||
        !equals("TERMOLE_EMPTY","")) return 14;
    const auto *pwd=std::getenv("PWD");
#endif
    if (!pwd || !fs::equivalent(pwd,fs::current_path())) return 16;
    return getchar()==(second ? '2' : '1') ? 0 : 17;
}

#ifdef _WIN32
static int snapshot_child()
{
    wchar_t value[32];
    if (!GetEnvironmentVariableW(L"a",value,32) || wcscmp(value,L"中文=1")) return 31;
    SetLastError(ERROR_SUCCESS);
    if (GetEnvironmentVariableW(L"EMPTY",value,32) || GetLastError()==ERROR_ENVVAR_NOT_FOUND) return 32;
    auto block=GetEnvironmentStringsW();
    if (!block) return 33;
    bool found=false;
    for (auto p=block;*p;p+=wcslen(p)+1)
        if (!wcscmp(p,L"=C:=C:\\dir")) found=true;
    FreeEnvironmentStringsW(block);
    return found ? 0 : 34;
}

static bool snapshot_test(const char *exe)
{
    using namespace std::literals;
    const auto block=L"A=中文=1\0EMPTY=\0=C:=C:\\dir\0\0"sv;
    if (!valid_windows_environment(block) || !valid_windows_environment(L"\0\0"sv)) return false;
    for (auto bad:{L""sv,L"A=x\0"sv,L"A=x\0\0B=y\0\0"sv,L"=x\0\0"sv,L"A\0\0"sv,L"\0B=y\0\0"sv})
        if (valid_windows_environment(bad)) return false;
    ScopedClientEnvironment scope(block.data());
    PtyOptions options;
    options.arguments={exe,"snapshot"};
    std::string error;
    auto child=Pty::spawn(options,error);
    if (!child) { std::fprintf(stderr,"snapshot: %s\n",error.c_str()); return false; }
    int status=child->wait();
    std::fprintf(stderr,"snapshot child status %d\n",status);
    return status==0;
}
#endif

int main(int argc,char **argv)
{
#ifdef _WIN32
    if (argc==2 && std::string_view(argv[1])=="snapshot") return snapshot_child();
    if (argc==1 && (!snapshot_test(argv[0]) || client_environment)) return 4;
#endif
    if (argc==2) {
        if (argv[1][0]=='0')
            return !equals("TERM_PROGRAM",nullptr) || !equals("COLORTERM","truecolor");
        return child(argv[1][0]=='2');
    }
    std::string error;
    PtyOptions options;
    options.arguments={argv[0],"0"};
    auto plain=Pty::spawn(options,error);
    if (!plain || plain->wait()!=0) return 3;
    options.arguments[1]="1";
    options.environment={"TERMOLE_TEST_64C87B=first中文","TERMOLE_EMPTY="};
    auto one=Pty::spawn(options,error);
    if (!one) { std::fprintf(stderr,"%s\n",error.c_str()); return 1; }
    options.arguments[1]="2";
    options.working_directory="..";
#ifdef _WIN32
    options.environment.insert(options.environment.end(),{"termole_test_64c87b=second=2","colorterm=custom","term_program=configured"});
#else
    options.environment.insert(options.environment.end(),{"TERMOLE_TEST_64C87B=second=2","COLORTERM=custom","TERM_PROGRAM=configured"});
#endif
    auto two=Pty::spawn(options,error);
    if (!two) { std::fprintf(stderr,"%s\n",error.c_str()); return 2; }
    one->write("1\r",2);
    two->write("2\r",2);
    int left=one->wait(),right=two->wait();
    std::fprintf(stderr,"child statuses %d %d\n",left,right);
    return left || right || !equals("TERM_PROGRAM","outer") || !equals("COLORTERM","outer") ||
           !equals("TERMOLE_TEST_64C87B",nullptr);
}
