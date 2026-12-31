// One admission point for CTest, independent legacy suites, builds and benchmarks.
// Atomic directory creation also arbitrates Win32 and WSL on the same checkout.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include "../src/common/win_handle.h"
#include "../src/common/win_command.h"
using termole::win::unique_handle;
using String=std::wstring;
#define S_(x) L##x
#define S(x) S_(x)
#else
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <sched.h>
#include <unistd.h>
#include <cerrno>
using String=std::string;
#define S(x) x
#endif

namespace fs=std::filesystem;
using Args=std::vector<String>;
static const fs::path gate=fs::path(S(CHECK_ROOT))/"build"/".termen-test-lock";
static const fs::path build=S(CHECK_BUILD);
static const fs::path owner=gate/"owner";

static std::string current()
{
    std::string value;
    std::ifstream(owner)>>value;
    return value;
}

struct Lease {
    std::string token;
    Lease()
    {
        fs::create_directories(gate.parent_path());
        bool waiting=false;
        auto until=std::chrono::steady_clock::now()+std::chrono::hours(2);
        while (!fs::create_directory(gate)) {
            if (!waiting) fprintf(stderr,"Queued behind %s at %s\n",current().c_str(),gate.string().c_str());
            waiting=true;
            if (std::chrono::steady_clock::now()>=until)
                throw std::runtime_error("Queue timeout; inspect owner before retrying. No test ran.");
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
        }
#ifdef _WIN32
        token="win-"+std::to_string(GetCurrentProcessId());
#else
        token="linux-"+std::to_string(getpid());
#endif
        token+="-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        std::ofstream file(owner);
        file<<token<<'\n';
        file.close();
        if (!file || current()!=token) throw std::runtime_error("Cannot publish test lease");
        fprintf(stderr,"Test lease %s\n",token.c_str());
    }
    ~Lease()
    {
        std::error_code ec;
        if (current()==token && fs::remove(owner,ec)) fs::remove(gate,ec);
        if (ec) fprintf(stderr,"Failed releasing test lease: %s\n",ec.message().c_str());
    }
};

#ifdef _WIN32
static bool isolated()
{
    wchar_t name[256];
    DWORD bytes;
    if (!GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()),UOI_NAME,name,sizeof name,&bytes))
        return false;
    const auto token=_wgetenv(L"TERMOLE_CHECK_LEASE");
    if (!token || wcsncmp(token,L"win-",4)) return false;
    return L"TermenCheck-"+String(token)==name || L"TermenInput-"+String(token+4)==name;
}

static int launch(const Lease &lease,const Args &args)
{
    const bool batch=args.front()==S(CHECK_CTEST);
    String id(lease.token.begin(),lease.token.end());
    String name=batch ? L"TermenInput-"+id.substr(4) : L"TermenCheck-"+id;
    auto previous=GetThreadDesktop(GetCurrentThreadId());
    HDESK desktop=CreateDesktopW(name.c_str(),nullptr,nullptr,0,GENERIC_ALL,nullptr);
    if (!desktop || !SetEnvironmentVariableW(L"TERMOLE_CHECK_LEASE",id.c_str()))
        throw std::runtime_error("Cannot create private desktop");
    // Keep text services alive across serial tests. Only this thread joins the
    // hidden desktop. Never switch the station's visible input desktop.
    HWND anchor=nullptr;
    if (batch) {
        if (!SetThreadDesktop(desktop)) throw std::runtime_error("Cannot join private desktop");
        anchor=CreateWindowW(L"STATIC",name.c_str(),WS_POPUP,0,0,1,1,nullptr,nullptr,nullptr,nullptr);
        if (!anchor || !SetEnvironmentVariableW(L"TERMOLE_TEST_DESKTOP",name.c_str()))
            throw std::runtime_error("Cannot create input anchor");
        SetFocus(anchor);
        if (GetFocus()!=anchor) throw std::runtime_error("Missing input focus");
    }
    unique_handle job(CreateJobObjectW(nullptr,nullptr));
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!job || !SetInformationJobObject(job.get(),JobObjectExtendedLimitInformation,&limits,sizeof limits))
        throw std::runtime_error("Cannot create test job");
    JOBOBJECT_CPU_RATE_CONTROL_INFORMATION cpu{};
    cpu.ControlFlags=JOB_OBJECT_CPU_RATE_CONTROL_ENABLE|JOB_OBJECT_CPU_RATE_CONTROL_HARD_CAP;
    cpu.CpuRate=2500;
    if (!SetInformationJobObject(job.get(),JobObjectCpuRateControlInformation,&cpu,sizeof cpu))
        throw std::runtime_error("Cannot limit test CPU");
    String cmd;
    for (auto &part:args) {
        if (!cmd.empty()) cmd+=L' ';
        cmd+=termole::win::quote_argument(part);
    }
    STARTUPINFOW si{};
    si.cb=sizeof si;
    si.lpDesktop=name.data();
    si.dwFlags=STARTF_USESTDHANDLES;
    SECURITY_ATTRIBUTES attr{sizeof attr,nullptr,TRUE};
    si.hStdInput=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&attr,
                             OPEN_EXISTING,0,nullptr);
    if (si.hStdInput==INVALID_HANDLE_VALUE ||
        !DuplicateHandle(GetCurrentProcess(),GetStdHandle(STD_OUTPUT_HANDLE),GetCurrentProcess(),
                         &si.hStdOutput,0,TRUE,DUPLICATE_SAME_ACCESS) ||
        !DuplicateHandle(GetCurrentProcess(),GetStdHandle(STD_ERROR_HANDLE),GetCurrentProcess(),
                         &si.hStdError,0,TRUE,DUPLICATE_SAME_ACCESS))
        throw std::runtime_error("Cannot redirect isolated output");
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr,cmd.data(),nullptr,nullptr,TRUE,
            CREATE_SUSPENDED|CREATE_NO_WINDOW|BELOW_NORMAL_PRIORITY_CLASS,nullptr,nullptr,&si,&pi))
        throw std::runtime_error("Cannot launch private test process");
    CloseHandle(si.hStdInput);
    CloseHandle(si.hStdOutput);
    CloseHandle(si.hStdError);
    if (!AssignProcessToJobObject(job.get(),pi.hProcess) || ResumeThread(pi.hThread)==DWORD(-1)) {
        TerminateProcess(pi.hProcess,1); // Suspended child has never executed.
        throw std::runtime_error("Cannot contain test process");
    }
    CloseHandle(pi.hThread);
    DWORD code=1;
    while (anchor && MsgWaitForMultipleObjects(1,&pi.hProcess,FALSE,INFINITE,QS_ALLINPUT)==WAIT_OBJECT_0+1) {
        MSG msg;
        while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&msg);
    }
    if (WaitForSingleObject(pi.hProcess,INFINITE)==WAIT_OBJECT_0)
        GetExitCodeProcess(pi.hProcess,&code);
    CloseHandle(pi.hProcess);
    job.reset();
    if (anchor) {
        auto start=GetTickCount64();
        if (!DestroyWindow(anchor) || !SetThreadDesktop(previous))
            throw std::runtime_error("Cannot detach private desktop");
        fprintf(stderr,"Private desktop window closed in %llu ms\n",GetTickCount64()-start);
    }
    if (!CloseDesktop(desktop)) throw std::runtime_error("Cannot close private desktop");
    return (int)code;
}
#else
static bool isolated()
{
    auto display=getenv("DISPLAY"), auth=getenv("XAUTHORITY");
    return display && *display==':' && auth && *auth && !getenv("WAYLAND_DISPLAY") &&
           !getenv("WAYLAND_SOCKET") && !getenv("WSL2_GUI_APPS_ENABLED");
}

static int launch(const Lease &lease,const Args &args)
{
    // An isolated X server owns its selections and receives no physical input.
    Args command={"xvfb-run","-a","--"};
    command.insert(command.end(),args.begin(),args.end());
    std::vector<char *> argv;
    for (auto &part:command) argv.push_back(part.data());
    argv.push_back(nullptr);
    if (prctl(PR_SET_CHILD_SUBREAPER,1)<0) throw std::runtime_error("Cannot supervise test tree");
    pid_t pid=fork();
    if (pid<0) throw std::runtime_error("fork failed");
    if (!pid) {
        for (auto key:{"DISPLAY","XAUTHORITY","WAYLAND_DISPLAY","WAYLAND_SOCKET","WSL2_GUI_APPS_ENABLED",
                       "DBUS_SESSION_BUS_ADDRESS","SESSION_MANAGER","XDG_RUNTIME_DIR"})
            unsetenv(key);
        cpu_set_t allowed,subset;
        CPU_ZERO(&subset);
        if (sched_getaffinity(0,sizeof allowed,&allowed)) _exit(125);
        for (int i=0;i<CPU_SETSIZE && CPU_COUNT(&subset)<2;++i)
            if (CPU_ISSET(i,&allowed)) CPU_SET(i,&subset);
        if (sched_setaffinity(0,sizeof subset,&subset) || setpriority(PRIO_PROCESS,0,10) ||
            setenv("TERMOLE_CHECK_LEASE",lease.token.c_str(),1)) _exit(125);
        execvp(argv[0],argv.data());
        perror("xvfb-run");
        _exit(125);
    }
    int result=125,status;
    for (;;) {
        pid_t ended=waitpid(-1,&status,0);
        if (ended<0 && errno==EINTR) continue;
        if (ended<0) break;
        if (ended==pid) result=WIFEXITED(status) ? WEXITSTATUS(status) : 128+WTERMSIG(status);
    }
    return result;
}
#endif

#ifdef _WIN32
int wmain(int argc,wchar_t **argv)
#else
int main(int argc,char **argv)
#endif
try {
    Args args(argv+1,argv+argc);
    auto token=getenv("TERMOLE_CHECK_LEASE");
    if (args.size()==1 && args.front()==S("--verify"))
        return token && *token && current()==token && isolated() ? 0 : 125;
    if (token) throw std::runtime_error("Nested scheduler denied");
    if (!args.empty() && args.front()==S("--")) {
        args.erase(args.begin());
        if (args.empty()) throw std::runtime_error("Expected a command after --");
    } else if (!args.empty() && args.front()==S("--build")) {
        args.erase(args.begin());
        args.insert(args.begin(),{S(CHECK_CMAKE),S("--build"),build.native(),S("--parallel"),S("2")});
    } else {
        args.insert(args.begin(),{S(CHECK_CTEST),S("--test-dir"),build.native(),S("--no-tests=error"),
                                  S("--output-on-failure")});
        args.emplace_back(S("-j1"));
    }
    Lease lease;
    return launch(lease,args);
} catch (const std::exception &e) {
    fprintf(stderr,"termen_check: %s\n",e.what());
    return 125;
}
