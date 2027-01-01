#include "process.h"

#include <fcntl.h>
#include <io.h>
#include <memory>
#include <process.h>
#include <shellapi.h>
wstring app, self;

wstring env(const wchar_t* name) {
    const auto value=_wgetenv(name);
    return value?value:L"";
}

TEST_F(Hosted,server_ready) {
    auto check=[](wstring args,DWORD code,string output="") {
        auto p=run_command(app+args,3000);
        EXPECT_EQ(p.status,code);
        EXPECT_EQ(p.out,output);
    };
    const auto path=L"托管 ready.pid";
    for (wstring flags:{L" -p \"托管 ready.pid\" -s",L" --server --print-pid=1",
                        L" --server --print-pid 2",L" -s -p 1"}) {
        wstring query;
        const bool redirect=flags==L" -s -p 1";
        {
            Process server(app+flags,Streams::output,CREATE_NO_WINDOW,redirect?path:nullptr);
            query=L" cli list --server "+to_wstring(server.pid);
            string record;
            if (redirect || flags.starts_with(L" -p ")) {
                // The PID file allows deletion. Redirected stdout must reopen exclusively.
                DWORD share=redirect?0:FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE;
                for (int i=0;i<200 && record.empty();++i) {
                    ASSERT_EQ(WaitForSingleObject(server.process.get(),10),WAIT_TIMEOUT);
                    unique_handle file(CreateFileW(path,GENERIC_READ,share,nullptr,OPEN_EXISTING,0,nullptr));
                    if (file.get()==INVALID_HANDLE_VALUE) continue;
                    char bytes[32];
                    DWORD n;
                    ASSERT_TRUE(ReadFile(file.get(),bytes,sizeof bytes,&n,nullptr));
                    record.assign(bytes,n);
                }
                if (!redirect) check(L" --server --print-pid \"托管 ready.pid\"",1);
            } else record=read_pipe(flags.ends_with(L"1")?server.out:server.err);
            ASSERT_EQ(record,to_string(server.pid)+"\n");
            ASSERT_TRUE(server.live());
            if (flags.ends_with(L"2")) {
                Process first(app+L" --client "+to_wstring(server.pid)+L" -- cmd.exe /d /c exit 19");
                ASSERT_EQ(first.finish(10000),19u);
                EXPECT_TRUE(server.live());
            }
            for (int n=0;n<3;++n) check(query,0,"[]\r\n");
        }
        EXPECT_EQ(fs::exists(path),redirect);
        check(query,1);
    }
    for (auto arg:{L" -p 1",L" --server --print-pid=",L" -s -s"}) check(arg,2);
    check(L" -s -p 3",1);
}

void wait_file(const char* path) {
    for (int i=0;i<200;++i) {
        if (fs::exists(path)) return;
        Sleep(10);
    }
    throw std::runtime_error(string("missing ")+path);
}


TEST_F(Hosted,hosted_examples) {
    Server server;
    std::ofstream("show.lua")<<"local t=require('termen') t.stdout.write(t.app.args()[1]) t.app.exit(0)";
    auto example=[](wstring command,string output) {
        auto p=run_command(command);
        EXPECT_EQ(p.status,0u);
        EXPECT_EQ(p.out,output);
    };
    example(app+L" cli list --server "+to_wstring(server.pid),"[]\r\n");
    example(app+L" --pipe --lua ./show.lua -- --help","--help");
    example(server.client()+L" --pipe -- cmd.exe /d /c echo --help","--help\r\n");
}

int main(int argc,char** argv) {
    wchar_t path[32768];
    auto n=GetModuleFileNameW(nullptr,path,std::size(path));
    if (!n || n>=std::size(path)) return 2;
    self=L"\""+wstring(path)+L"\"";
    app=L"\""+(fs::path(path).parent_path()/L"termen.exe").wstring()+L"\"";
    string role=argc>1?argv[1]:"";
    if (role.empty() || role.starts_with("--")) {
        const auto runner=fs::path(path).parent_path()/L"termen_check.exe";
        if (_wspawnl(_P_WAIT,runner.c_str(),L"termen_check",L"--verify",nullptr)!=0) return 125;
        if (!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) return 5;
        testing::InitGoogleTest(&argc,argv);
        return run_checked_tests();
    }
    if (role=="visual") return child();
    _setmode(_fileno(stdin),_O_BINARY);
    _setmode(_fileno(stdout),_O_BINARY);
    if (role=="wire") {
        std::cout.put(char(255)).flush();
        std::cout<<std::cin.rdbuf();
        std::cerr.put(char(254));
        return 37;
    }
    if (role=="directory") {
        const auto mark=std::getenv("TERMOLE_CHILD_MARK");
        if (!mark) return 1;
        std::cout<<mark<<"/"<<fs::current_path().filename().string()<<std::endl;
        Sleep(20000);
        return 0;
    }
    if (role=="uri" && argc==3) {
        auto directory=fs::canonical("../tests").generic_u8string();
        std::cout<<"\033]7;file://"<<(string(argv[2])=="local"?"":argv[2])<<"/"
                 <<reinterpret_cast<const char*>(directory.c_str())<<"\a";
        return 0;
    }
    if (role=="bell") { std::cout<<"\a"; return 0; }
    if (role=="copy" && (argc==2 || argc==3)) {
        std::cout<<std::cin.rdbuf();
        return argc==2 ? 0 : std::stoi(argv[2]);
    }
    if (role=="source") {
        require(SetConsoleOutputCP(CP_UTF8));
        require(SetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE),ENABLE_PROCESSED_OUTPUT|ENABLE_VIRTUAL_TERMINAL_PROCESSING));
        require(SetConsoleMode(GetStdHandle(STD_INPUT_HANDLE),ENABLE_VIRTUAL_TERMINAL_INPUT));
        std::cout<<"\033]8;;"<<uri<<"\ahttps://other.invalid\033]8;;\a\r\nid:AB 42 rev:dead\033P+q5846\033\\"<<std::flush;
        for (auto byte:string("\033P1+r5846\033\\")) if (std::cin.get()!=byte) return 126;
        std::cout<<"\033[?1000h\033[?1006h\033]2;url-launch-ready\a"<<std::flush;
        if (std::cin.get()!='!') return 127;
        std::cout<<"\033[?1000l\033[?1006l\033]2;prompt-input-isolated\a";
        return 0;
    }
    if (role=="sink" && (argc==4 || argc==5)) {
        int count;
        std::unique_ptr<LPWSTR[],decltype(&LocalFree)> args(
            CommandLineToArgvW(GetCommandLineW(),&count),LocalFree);
        if (!args || count!=argc) return 1;
        std::ofstream result(args[2],std::ios::binary);
        if (argc==5) result<<argv[3]<<":";
        auto value=fs::path(args[argc-1]).u8string();
        result.write(reinterpret_cast<const char*>(value.data()),value.size());
        return result?23:1;
    }
    if (role=="hold" || role=="detached" || role=="profile") {
        if (argc!=3) return 2;
        unique_handle event(OpenEventA(SYNCHRONIZE,FALSE,argv[2]));
        if (!event.get() || WaitForSingleObject(event.get(),25000)!=WAIT_OBJECT_0) return 53;
        if (role=="hold") return 47;
        if (role=="profile") return fs::path(env(L"XDG_CONFIG_HOME"))==fs::current_path()/"client"?37:51;
        if (env(L"TERMOLE_CLIENT_MARK")==L"第一=one") std::ofstream("finished")<<"ok";
        return 42;
    }
    if (role=="forwarded" || role=="inherited") {
        if (env(L"TERMOLE_FROM_CLI")!=L"cli" || env(L"TERMOLE_OVERRIDE")!=L"config" ||
            env(L"TERMOLE_FROM_SCRIPT")!=L"script" || !env(L"TERMOLE_EMPTY").empty() ||
            env(L"TERMOLE_VALUE")!=L"中文=a=b") return 51;
        auto mark=env(L"TERMOLE_CLIENT_MARK")+L"|"+env(L"TERMOLE_SERVER_ONLY");
        return mark==(role=="forwarded"?L"第一=one|":L"server|yes")?37:52;
    }
    if (role=="startup") {
        auto exe=fs::path(path).parent_path()/L"termen.exe";
        auto handle=_wspawnl(_P_NOWAIT,exe.c_str(),L"termen",L"-dinfo",L"--pipe",L"-c",
                             L"gate.lua",L"--",L"cmd.exe",L"/d",L"/c",L"echo unexpected>abandoned",nullptr);
        if (handle==-1) return 1;
        unique_handle child(reinterpret_cast<HANDLE>(handle));
        std::cout<<GetProcessId(child.get())<<std::endl;
        return std::cin.get()==EOF?12:13;
    }
    if (role=="caller") {
        if (argc!=3 && argc!=4) return 2;
        string mode=argv[2];
        if (mode!="idle" && mode!="writer") return 2;
        auto target=app;
        if (argc==4) {
            string pid=argv[3];
            if (pid.empty() || pid.find_first_not_of("0123456789")!=string::npos) return 2;
            target+=L" --client "+wstring(pid.begin(),pid.end());
        }
        Process p(target+L" --pipe -- "+self+(mode=="idle"?L" idle":L" writer"));
        std::cout<<p.pid<<" "<<read_pipe(p.out,7000,'\n')<<std::flush;
        if (mode=="writer") return p.finish(30000);
        int input=std::cin.get();
        // Leave the client running so only Termen can observe this caller exiting.
        p.process.reset();
        return input==EOF?12:13;
    }
    if (role=="leaf") { Sleep(30000); return 0; }
    if (role!="idle" && role!="tree" && role!="writer" && role!="blocked") return 2;
    std::cout<<GetCurrentProcessId();
    if (role=="writer" || role=="blocked") {
        std::cout<<std::endl;
        if (role=="blocked") { std::cerr<<"tty only\n"; Sleep(60000); }
        else while (std::cout) std::cout<<string(65536,'x');
        return 1;
    }
    Process leaf(self+L" leaf",Streams::none);
    std::cout<<" "<<leaf.pid<<std::endl;
    leaf.process.reset();
    if (role=="idle") { Sleep(30000); return 0; }
    return std::cin.get()==EOF?19:21;
}
