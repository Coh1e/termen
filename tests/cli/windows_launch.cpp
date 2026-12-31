#include "spawn_args.h"
#include "cli/parser.h"
#include "common/win_command.h"
#include "platform/terminal_environment.h"
#include <windows.h>
#include <shellapi.h>
#include <algorithm>
#include <barrier>
#include <cstdio>
#include <thread>
#include <vector>

namespace {
bool capture(int argc,const wchar_t **argv)
{
    const std::vector<std::wstring_view> expected{
        L"--config",L"a b",L"--script",L"中文",L"-D",L"C:\\a b\\",L"-W",L"90x24",L"-F",
        L"-o",L"title=a\"b",L"-o",L"shell=cmd /c echo ok"};
    if (!std::ranges::equal(expected, std::span(argv,argc))) return false;
    std::wstring command=L"termen.exe";
    for (auto item:expected) termole::win::append_argument(command,item);
    termole::win::append_argument(command,L"");
    int count=0;
    auto decoded=CommandLineToArgvW(command.c_str(),&count);
    if (!decoded) return false;
    bool ok=count==argc+2 && !*decoded[count-1] &&
            std::ranges::equal(expected,std::span(decoded+1,argc));
    LocalFree(decoded);
    return ok;
}

bool isolated()
{
    using namespace termole::platform;
    std::barrier ready(2);
    auto worker=[&](const wchar_t *base,bool& passed) {
        {
            ScopedClientEnvironment outer(base);
            ready.arrive_and_wait();
            if (client_environment!=base) return;
            { ScopedClientEnvironment inner(nullptr); }
            if (client_environment!=base) return;
        }
        passed=client_environment==nullptr;
    };
    bool a=false,b=false;
    std::jthread first(worker,L"A=1\0",std::ref(a));
    std::jthread second(worker,L"A=2\0",std::ref(b));
    first.join();
    second.join();
    return a && b && !client_environment;
}
}

int main()
{
    if (!isolated()) { std::fputs("thread-local environment leaked\n",stderr); return 1; }
    const wchar_t *changes[]={L"title=a\"b"};
    spawn_settings settings{L"a b",L"中文",L"C:\\a b\\",L"90x24",L"shell=cmd /c echo ok",
                            changes,1,false,false,true};
    DWORD before=0,after=0;
    // Initialize the Shell32 test oracle before measuring product handles.
    // Its first invocation alone opens two process-lifetime handles on Windows.
    int count=0;
    auto probe=CommandLineToArgvW(L"probe",&count);
    if (!probe) return 9;
    LocalFree(probe);
    if (!GetProcessHandleCount(GetCurrentProcess(),&before)) return 2;
    for (int i=0;i<512;++i) {
        if (!launch_terminal(&settings,capture,nullptr)) return 3;
        if (launch_terminal(&settings,[](int,const wchar_t**){return false;},nullptr)) return 4;
        const wchar_t *argv[]={L"t",L"--env",L"X=1",L"-o",L"term=x",L"-t",L"y"};
        auto request=cli_parse(7,argv);
        if (!request || !request->valid) return 5;
        cli_release(request);
    }
    std::wstring too_long(32768,L'x');
    settings.config=too_long.c_str();
    if (launch_terminal(&settings,nullptr,nullptr)) return 6;
    if (!HeapValidate(GetProcessHeap(),0,nullptr)) return 7;
    if (!GetProcessHandleCount(GetCurrentProcess(),&after) || before!=after) {
        std::fprintf(stderr,"process handles %lu -> %lu\n",before,after);
        return 8;
    }
    return 0;
}
