#include "spawn_args.h"
#include <climits>
#include <vector>
#ifdef _WIN32
#include "common/win_command.h"
#include "common/win_handle.h"
#endif

using termole::NativeText;

namespace {
// Build all strings before taking any pointers. Short strings can move
// with the vector even when the final allocation is otherwise unchanged.
std::vector<NativeText> arguments(const spawn_settings& settings)
{
    std::vector<NativeText> args;
    auto flag=[&](std::string_view name) { args.emplace_back(name.begin(),name.end()); };
    auto pair=[&](std::string_view name,const native_char *value) {
        if (value) {
            flag(name);
            args.emplace_back(value);
        }
    };
    pair("--config",settings.config);
    pair("--script",settings.script);
    pair("-D",settings.directory);
    pair(settings.pixels ? "-w" : "-W",settings.grid);
    if (settings.fullscreen) flag("-F");
    else if (settings.maximized) flag("-m");
    for (size_t i=0;i<settings.count;++i) pair("-o",settings.overrides[i]);
    pair("-o",settings.shell);
    return args;
}
}

bool launch_terminal(const spawn_settings *settings,bool (*hosted)(int,const native_char **),void *children)
try {
    auto args=arguments(*settings);
    if (hosted) {
        if (args.size()>INT_MAX) return false;
        std::vector<const native_char*> pointers;
        for (const auto& arg:args) pointers.push_back(arg.c_str());
        pointers.push_back(nullptr);
        return hosted(static_cast<int>(args.size()),pointers.data());
    }
#ifdef _WIN32
    (void)children;
    std::wstring exe(32768,L'\0');
    const DWORD n=GetModuleFileNameW(nullptr,exe.data(),static_cast<DWORD>(exe.size()));
    if (!n || n>=exe.size()) return false;
    exe.resize(n);
    std::wstring line=L"termen.exe";
    for (const auto& arg:args) {
        termole::win::append_argument(line,arg);
        if (line.size()>=32767) return false;
    }
    STARTUPINFOW startup{};
    startup.cb=sizeof startup;
    PROCESS_INFORMATION child{};
    if (!CreateProcessW(exe.c_str(),line.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,
                        nullptr,nullptr,&startup,&child)) return false;
    termole::win::unique_handle process(child.hProcess),thread(child.hThread);
    return true;
#else
    char program[]="termen";
    std::vector<char*> pointers{program};
    for (auto& arg:args) pointers.push_back(arg.data());
    pointers.push_back(nullptr);
    return launch_local_terminal(children,pointers.data());
#endif
} catch (...) { return false; }
