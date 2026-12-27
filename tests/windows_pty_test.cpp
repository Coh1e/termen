#include "platform/pty.h"
#include "platform/windows_pty.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

static int failures = 0;

static void check(bool condition, const char* what)
{
    if (condition) std::printf("PASS: %s\n", what);
    else {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

struct Capture {
    std::string replies;
    int bells = 0;
};

static void probe_focus()
{
    using namespace termole::platform;
    const char *actions[] = {"h","l","l\033[?1042s\033[?1042h\033[?1042r",
                             "h\033[?1042s\033[?1042l\033[?1042r"};
    for (int i = 0; i < 4; ++i) {
        Capture capture;
        termole_vt *vt = nullptr;
        check(termole_vt_create(80,24,&vt) == TERMOLE_CORE_OK,"create capture VT");
        if (!vt) return;
        const termole_vt_callbacks callbacks = {
            &capture, [](void *ptr, const void *data, size_t size) {
                static_cast<Capture *>(ptr)->replies.append(static_cast<const char *>(data),size);
            }, [](void *ptr) { ++static_cast<Capture *>(ptr)->bells; }, nullptr
        };
        termole_vt_set_callbacks(vt,&callbacks);
        termole_vt_focus(vt,i < 2);
        PtyOptions options;
        options.arguments = {"cmd.exe","/d","/q","/c","echo",
                             std::string("\033[?1042") + actions[i] + "\033[?1042$p\a"};
        std::string error;
        auto pty = Pty::spawn(options,error);
        check(pty != nullptr,"spawn console focus probe");
        if (pty) {
            std::string raw;
            char bytes[1024];
            for (;;) {
                auto n = pty->read(bytes,sizeof bytes);
                if (n <= 0) break;
                raw.append(bytes,n);
                termole_vt_feed(vt,bytes,n);
                if (raw.find('\a') != std::string::npos) break;
            }
            check(pty->wait() == 0,"focus probe child exit");
            pty->close();
            bool enabled = i == 0 || i == 3;
            std::string expected = std::string("\033[?62;4;22;28c") + (i < 2 ? "\033[I" : "\033[O") +
                                   (enabled ? "\033[?1042;1$y" : "\033[?1042;2$y");
            if (capture.replies != expected || capture.bells != enabled) {
                fprintf(stderr,"action %d bell=%d replies=%s raw=%s\n",i,capture.bells,capture.replies.c_str(),raw.c_str());
                ++failures;
            }
        }
        termole_vt_free(vt);
    }
}

static constexpr char sized_packet[]="\033]66;w=3;extended-payload\a";
static constexpr char marker[]="OSC66-END";

static int sized_child()
{
    HANDLE out=GetStdHandle(STD_OUTPUT_HANDLE);
    if (!SetConsoleMode(out,ENABLE_PROCESSED_OUTPUT|ENABLE_VIRTUAL_TERMINAL_PROCESSING)) return 2;
    DWORD n;
    for (size_t i=0;i<sizeof sized_packet-1;i++)
        if (!WriteFile(out,sized_packet+i,1,&n,nullptr) || n!=1) return 3;
    return WriteFile(out,marker,sizeof marker-1,&n,nullptr) && n==sizeof marker-1 ? 0 : 4;
}

static void probe_sized()
{
    using namespace termole::platform;
    wchar_t exe[32768];
    DWORD length=GetModuleFileNameW(nullptr,exe,32768);
    if (!length || length>=32768) { check(false,"resolve OSC 66 probe"); return; }
    WindowsPtyOptions options;
    options.program=exe;
    options.arguments={L"--sized-child"};
    auto child=WindowsPty::spawn_native(options);
    check(child.has_value(),"spawn OSC 66 probe");
    if (!child) return;
    std::string raw;
    char buf[512];
    while (raw.size()<65536 && raw.find(marker)==std::string::npos) {
        auto n=(*child)->read_output(buf,sizeof buf);
        if (!n || !*n) break;
        raw.append(buf,*n);
    }
    check((*child)->wait()==0,"OSC 66 child exit");
    (*child)->close();
    check(raw.find(marker)!=std::string::npos,"ConPTY sent text after OSC 66");
    if (raw.find(sized_packet)==std::string::npos) {
        std::fprintf(stderr,"ConPTY output:");
        for (unsigned char c:raw) std::fprintf(stderr," %02x",c);
        std::fprintf(stderr,"\n");
    }
    check(raw.find(sized_packet)!=std::string::npos,"ConPTY preserves OSC 66 bytes");
}

static int outer_console(const char *pid)
{
    using namespace termole::platform;
    wchar_t client[32768], probe[32768];
    if (!GetEnvironmentVariableW(L"TERMOLE_PROBE_EXE",client,32768) ||
        !GetModuleFileNameW(nullptr,probe,32768)) return 61;
    WindowsPtyOptions options;
    options.program=client;
    if (pid) options.arguments={L"--client",std::to_wstring(std::stoul(pid))};
    options.arguments.insert(options.arguments.end(),{L"--pipe",L"--stderr",L"--",probe,L"--hosted-echo"});
    auto outer=WindowsPty::spawn_native(options);
    if (!outer) return 62;
    auto& pty=**outer;
    std::string seen;
    std::thread reader([&] {
        char buf[2048];
        for (;;) {
            auto n=pty.read_output(buf,sizeof buf);
            if (!n || !*n) break;
            seen.append(buf,*n);
        }
    });
    const bool sent=pty.write_input("from-outer\r").has_value();
    if (!sent) (void)pty.terminate_process(true);
    int code=pty.wait();
    pty.close_console();
    reader.join();
    if (!sent) return 67;
    if (code!=37) return code ? code : 63;
    if (seen.find("result-37")==std::string::npos) return 64;
    if (seen.find("diagnostic-38")==std::string::npos) return 65;
    return 0;
}

static void probe_launch_owners()
{
    using namespace termole::platform;
    wchar_t exe[32768];
    const DWORD n=GetModuleFileNameW(nullptr,exe,32768);
    if (!n || n>=32768) { check(false,"resolve owner probe"); return; }
    STARTUPINFOW startup{sizeof startup};
    PROCESS_INFORMATION process{};
    wchar_t command[]=L"probe --exited-owner";
    if (!CreateProcessW(exe,command,nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&process)) {
        check(false,"start owner probe");
        return;
    }
    CloseHandle(process.hThread);
    termole::win::unique_handle exited(process.hProcess);
    DWORD code=0;
    if (WaitForSingleObject(exited.get(),5000)!=WAIT_OBJECT_0 ||
        !GetExitCodeProcess(exited.get(),&code) || code!=42) {
        check(false,"wait for exited owner");
        return;
    }
    const auto name=L"Local\\TermoleLaunch-"+std::to_wstring(GetCurrentProcessId());
    termole::win::unique_handle ran(CreateEventW(nullptr,TRUE,FALSE,name.c_str()));
    if (!ran || GetLastError()==ERROR_ALREADY_EXISTS) { check(false,"create launch marker"); return; }
    // The application supplies one liveness callback. Model both historical
    // process owners here without adding handles to the public session ABI.
    struct Owners { HANDLE caller,client; unsigned checks=0; };
    const HANDLE live=GetCurrentProcess();
    Owners pairs[]={{exited.get(),nullptr},{nullptr,exited.get()},
                    {live,exited.get()},{exited.get(),live},{nullptr,live}};
    WindowsPtyOptions options;
    options.program=exe;
    options.arguments={L"--launch-marker",name};
    options.owner_alive=[](void *context) {
        auto &owners=*static_cast<Owners *>(context);
        ++owners.checks;
        return (!owners.caller || WaitForSingleObject(owners.caller,0)==WAIT_TIMEOUT) &&
               (!owners.client || WaitForSingleObject(owners.client,0)==WAIT_TIMEOUT);
    };
    for (auto &owners:pairs) {
        options.owner_context=&owners;
        auto result=WindowsPty::spawn_native(options);
        check(owners.checks==1,"checked owners before launch");
        if (owners.caller==exited.get() || owners.client==exited.get()) {
            check(!result && result.error().status==TERMOLE_STATUS_INVALID_STATE,
                  "reject exited caller or client");
            check(WaitForSingleObject(ran.get(),0)==WAIT_TIMEOUT,"rejected child did not run");
        } else {
            check(result && (*result)->wait()==7 && WaitForSingleObject(ran.get(),0)==WAIT_OBJECT_0,
                  "live client runs marker and returns 7");
        }
        if (result) (*result)->close();
    }
}

// Mirror hosted.zig checkExitCodes. A repeated launch must fail with a small
// positive status so even a client that mistakes negative codes for "run"
// cannot keep reissuing the same command.
static int exit_probe(const char *marker, bool pipes, bool custom, DWORD status)
{
    HANDLE file=CreateFileA(marker,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (file==INVALID_HANDLE_VALUE) return 71;
    CloseHandle(file);
    HANDLE output=CreateFileW(L"CONOUT$",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,
                              nullptr,OPEN_EXISTING,0,nullptr);
    if (output==INVALID_HANDLE_VALUE) return 72;
    termole::win::unique_handle screen(output);
    CONSOLE_SCREEN_BUFFER_INFO info{};
    if (!screen || !GetConsoleScreenBufferInfo(screen.get(),&info) ||
        info.dwSize.X!=(custom ? 55 : 80) || info.dwSize.Y!=(custom ? 12 : 24)) return 72;
    if (custom && std::filesystem::current_path().filename()!=L"tests") return 73;
    if (pipes) {
        DWORD n=0;
        if (!WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),"\xff\0\x80",3,&n,nullptr) || n!=3 ||
            !WriteFile(GetStdHandle(STD_ERROR_HANDLE),"diagnostic",10,&n,nullptr) || n!=10) return 74;
    }
    ExitProcess(status);
}

int main(int argc, char **argv)
{
    using namespace termole::platform;
    if (argc==6 && !std::strcmp(argv[1],"--exit-probe"))
        return exit_probe(argv[2],!std::strcmp(argv[3],"pipes"),!std::strcmp(argv[4],"custom"),
                          std::stoul(argv[5]));
    if (argc==2 && !std::strcmp(argv[1],"--exited-owner")) return 42;
    if (argc==3 && !std::strcmp(argv[1],"--launch-marker")) {
        termole::win::unique_handle marker(OpenEventA(EVENT_MODIFY_STATE,FALSE,argv[2]));
        return marker && SetEvent(marker.get()) ? 7 : 3;
    }
    if (argc==3 && !std::strcmp(argv[1],"--hosted-console")) return outer_console(argv[2]);
    if (argc==2 && !std::strcmp(argv[1],"--direct-console")) return outer_console(nullptr);
    if (argc==2 && !std::strcmp(argv[1],"--hosted-echo")) {
        char line[64];
        if (!fgets(line,sizeof line,stdin) || std::strncmp(line,"from-outer",10)) return 66;
        std::puts("result-37");
        std::fputs("diagnostic-38\n",stderr);
        return 37;
    }
    if (argc==2 && !std::strcmp(argv[1],"--sized-child")) return sized_child();
    bool bad_cache = argc == 2 && !std::strcmp(argv[1], "--bad-cache");
    if (bad_cache) {
        namespace fs = std::filesystem;
        const auto cache = fs::current_path() / ("conpty-invalid-" + std::to_string(GetCurrentProcessId()) +
                                                  "-" + std::to_string(GetTickCount64()));
        const auto folder = cache / "Termole" / "conpty-1.25.261109001";
        if (!fs::create_directory(cache) || !fs::create_directories(folder) ||
            !SetEnvironmentVariableW(L"LOCALAPPDATA",cache.c_str())) return 1;
        const auto dll = folder / "conpty.dll";
        auto entry = FindResourceW(nullptr,MAKEINTRESOURCEW(401),RT_RCDATA);
        if (!entry) return 1;
        auto size = SizeofResource(nullptr,entry);
        std::ofstream(dll,std::ios::binary) << std::string(size,'x');
        if (fs::file_size(dll) != size) return 1;
        const auto &api = termole::win::console_api();
        check(api.create == ::CreatePseudoConsole && api.resize == ::ResizePseudoConsole &&
              api.close == ::ClosePseudoConsole, "reject a mismatched runtime of the correct size");
        check(std::ifstream(dll,std::ios::binary).get() == 'x' && !fs::exists(folder / "OpenConsole.exe"),
              "leave unrelated cache contents intact");
        fs::remove(dll);
        fs::remove(folder);
        fs::remove(cache / "Termole");
        fs::remove(cache);
        return failures != 0;
    }
    bool fallback = argc == 2 && !std::strcmp(argv[1], "--system");
    if (fallback) SetEnvironmentVariableW(L"LOCALAPPDATA", nullptr);
    const auto &runtime = termole::win::console_api();
    if (fallback || !FindResourceW(nullptr,MAKEINTRESOURCEW(401),RT_RCDATA)) {
        check(runtime.create == ::CreatePseudoConsole && runtime.resize == ::ResizePseudoConsole &&
              runtime.close == ::ClosePseudoConsole, "system console fallback");
    } else {
        check(runtime.create != ::CreatePseudoConsole && runtime.resize != ::ResizePseudoConsole &&
              runtime.close != ::ClosePseudoConsole, "packaged console runtime");
        if (runtime.create != ::CreatePseudoConsole) probe_focus();
    }
    probe_sized();
    probe_launch_owners();
    WindowsPtyOptions owned;
    owned.program=L"cmd.exe";
    owned.arguments={L"/d",L"/q",L"/c",L"exit 7"};
    bool live=false;
    owned.owner_context=&live;
    owned.owner_alive=[](void *p) { return *static_cast<bool *>(p); };
    auto rejected=WindowsPty::spawn_native(owned);
    check(!rejected && rejected.error().status==TERMOLE_STATUS_INVALID_STATE,
          "reject disconnected owner before command resumes");
    live=true;
    auto accepted=WindowsPty::spawn_native(owned);
    check(accepted && (*accepted)->wait()==7,"live owner can still launch");
    if (accepted) (*accepted)->close();
    WindowsPtyOptions invalid;
    invalid.program = L"cmd.exe";
    for (int i=0;i<4;++i) {
        auto malformed=invalid;
        std::wstring *fields[]={&malformed.program,&malformed.command_line,
                                &malformed.stdin_path,&malformed.stdout_path};
        fields[i]->append(L"\0suffix",7);
        auto attempt=WindowsPty::spawn_native(malformed);
        check(!attempt && attempt.error().status==TERMOLE_STATUS_INVALID_ARGUMENT &&
              attempt.error().message.find("NUL")!=std::string::npos,
              "reject embedded NUL in native launch options");
    }
    invalid.stdout_path = L"unused-output.txt";
    auto missing_path = WindowsPty::spawn_native(invalid);
    check(!missing_path && missing_path.error().status == TERMOLE_STATUS_INVALID_ARGUMENT,
          "reject incomplete file redirection before opening paths");

    invalid.stdout_path.clear();
    invalid.stdin_handle = ::GetStdHandle(STD_INPUT_HANDLE);
    if (!invalid.stdin_handle) invalid.stdin_handle = INVALID_HANDLE_VALUE;
    auto missing_handle = WindowsPty::spawn_native(invalid);
    check(!missing_handle && missing_handle.error().status == TERMOLE_STATUS_INVALID_ARGUMENT,
          "reject incomplete direct handle redirection before spawning");

    PtyOptions options;
    options.arguments = { "cmd.exe", "/c", "echo", "WINDOWS-PTY" };
    options.columns = 80;
    options.rows = 24;
    std::string error;
    auto pty = Pty::spawn(options, error);
    check(pty != nullptr, "spawn windows ConPTY");
    if (!pty) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }

    check(pty->resize(100, 30, error), "resize windows ConPTY");

    std::string output;
    char buffer[1024];
    bool found = false;
    for (int attempt = 0; attempt < 100; ++attempt) {
        const ssize_t read = pty->read(buffer, sizeof(buffer));
        if (read > 0) {
            output.append(buffer, static_cast<size_t>(read));
            if (output.find("WINDOWS-PTY") != std::string::npos) {
                found = true;
                break;
            }
        }
    }
    check(found, "ConPTY child output arrives");
    check(pty->wait() == 0, "ConPTY child exit code");
    pty->close();

    if (failures != 0) {
        std::fprintf(stderr, "%d windows pty check(s) failed\n", failures);
        return 1;
    }
    std::printf("PASS: windows ConPTY pty\n");
    return 0;
}
