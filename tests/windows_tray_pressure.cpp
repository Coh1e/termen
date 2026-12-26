#include "session/session.h"
#include <chrono>
#include <cstdio>
#include <thread>

using namespace std::chrono_literals;

static constexpr unsigned count = 8192;

static int produce()
{
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!SetConsoleMode(out,ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING)) return 2;
    for (unsigned i=0; i<count; i+=128) {
        std::string chunk;
        for (unsigned j=i; j<i+128; ++j)
            chunk += "\033]99;i=" + std::to_string(j) + ":p=alive;\a";
        DWORD written;
        if (!WriteFile(out,chunk.data(),static_cast<DWORD>(chunk.size()),&written,nullptr)
            || written!=chunk.size()) return 3;
    }
    return 0;
}

struct Progress {
    unsigned next = 0;
    bool ordered = true;
};

static void check(void *context,tray_action action,unsigned,const char *bytes,size_t size)
{
    auto& p=*static_cast<Progress*>(context);
    if (action!=TRAY_ALIVE || std::string_view(bytes,size)!=std::to_string(p.next))
        p.ordered=false;
    ++p.next;
}

static bool exercise(bool cancel)
{
    std::wstring path(32768,L'\0');
    const auto n=GetModuleFileNameW(nullptr,path.data(),static_cast<DWORD>(path.size()));
    if (!n || n>=path.size()) return false;
    path.resize(n);
    termole::SessionOptions options;
    options.program=path;
    options.arguments={L"--produce"};
    options.tray_controls=true;
    auto result=termole::NativeSession::create(options);
    if (!result) {
        std::fprintf(stderr,"%s\n",result.error().message.c_str());
        return false;
    }
    auto& session=**result;
    const auto deadline=std::chrono::steady_clock::now()+7s;
    while (!session.tray_backpressured()) {
        if (!session.running() || std::chrono::steady_clock::now()>=deadline) {
            std::fputs("Reader did not reach tray backpressure\n",stderr);
            return false;
        }
        std::this_thread::sleep_for(2ms);
    }
    if (cancel) {
        const auto start=std::chrono::steady_clock::now();
        if (!session.terminate() || session.tray_backpressured() || session.running()) return false;
        const auto elapsed=std::chrono::steady_clock::now()-start;
        std::printf("Stopped blocked reader in %lld ms\n",
                    static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count()));
        return elapsed<3s;
    }
    Progress progress;
    termole_shell_batch batch{};
    for (;;) {
        const bool finished=!session.running();
        session.take_shell_events(batch);
        session.dispatch_tray(check,&progress);
        if (finished) break;
        if (std::chrono::steady_clock::now()>=deadline) return false;
        WaitForSingleObject(session.data_event(),10);
    }
    std::printf("Drained %u controls, ordered=%d\n",progress.next,progress.ordered);
    return progress.ordered && progress.next==count && session.exit_code().value_or(-1)==0;
}

int main(int argc,char **argv)
{
    if (argc==2 && std::string_view(argv[1])=="--produce") return produce();
    return exercise(false) && exercise(true) ? 0 : 1;
}
