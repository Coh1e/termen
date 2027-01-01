#include "process.h"

#include <future>
#include <random>
#include <optional>
#include <regex>
#include <set>
#include <sstream>
// Hold real process handles across exit. A PID can be reused before the assertion.
std::vector<unique_handle> descendants(Process& p,unsigned expected,DWORD timeout) {
    std::istringstream ids(read_pipe(p.out,timeout,'\n'));
    std::vector<unique_handle> handles;
    for (DWORD id;ids>>id;) {
        auto& h=handles.emplace_back(OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,id));
        require(h && WaitForSingleObject(h.get(),0)==WAIT_TIMEOUT);
    }
    if (!ids.eof() || handles.size()!=expected) throw std::runtime_error("invalid process tree");
    return handles;
}

void stopped(const std::vector<unique_handle>& tree,ULONGLONG end) {
    for (auto& h:tree) {
        auto now=GetTickCount64();
        ASSERT_EQ(WaitForSingleObject(h.get(),now<end?DWORD(end-now):0),WAIT_OBJECT_0) << GetProcessId(h.get());
    }
}

TEST_F(Hosted,hosted_startup) {
    fs::copy_file(fs::path(SCRIPT).parent_path()/"hosted_gate.lua","gate.lua");
    std::ofstream("release")<<"wait";
    Process caller(self+L" startup");
    auto child=descendants(caller,1,5000);
    wait_file("waiting");
    ASSERT_EQ(WaitForSingleObject(child.front().get(),0),WAIT_TIMEOUT);
    caller.in.reset();
    // Keep the exited caller's handle open until the spawn decision is final.
    ASSERT_EQ(caller.finish(2000),12u);
    std::ofstream("release")<<"go";
    stopped(child,GetTickCount64()+5000);
    EXPECT_TRUE(fs::exists("released"));
    EXPECT_EQ(read_pipe(caller.err).find("pipe started"),string::npos);
    EXPECT_FALSE(fs::exists("abandoned"));
}

TEST_F(Hosted,hosted_shutdown) {
    Server server;
    const auto cmd=server.client()+L" --pipe -- "+self+L" idle";
    Process first(cmd),second(cmd);
    auto a=descendants(first,2,5000),b=descendants(second,2,5000);
    std::set<DWORD> ids;
    for(auto tree:{&a,&b}) for(auto& h:*tree) {
        ASSERT_EQ(WaitForSingleObject(h.get(),0),WAIT_TIMEOUT);
        ids.insert(GetProcessId(h.get()));
    }
    ASSERT_EQ(ids.size(),4u);
    ASSERT_TRUE(first.live() && second.live());
    auto end=GetTickCount64()+5000;
    server.kill();
    server.finish();
    stopped(a,end);
    stopped(b,end);
    for (auto p:{&first,&second}) {
        auto now=GetTickCount64();
        EXPECT_NE(p->finish(now<end?DWORD(end-now):0),0u);
    }
}

bool window(const wstring& title,DWORD pid,DWORD timeout,int zoom=-1) {
    auto end=GetTickCount64()+timeout;
    do {
        HWND w=FindWindowW(L"TermenCGui",title.c_str());
        DWORD actual=0;
        if (w) GetWindowThreadProcessId(w,&actual);
        if (pid?actual==pid && (zoom<0 || !!IsZoomed(w)==zoom):!w) return true;
        if (timeout) Sleep(20);
    } while (GetTickCount64()<end);
    return false;
}

struct PipePeer : Process {
    explicit PipePeer(const Server& server)
        :Process(server.client()+L" --pipe -- cmd.exe /d /q /c echo ready&set /p token=&exit /b 37") {
        EXPECT_EQ(read_pipe(out,5000,'\n'),"ready\r\n");
    }
    void release() {
        send("finish\r\n");
        EXPECT_EQ(finish(),37u);
    }
};

TEST_F(Hosted,hosted_sessions) {
    Server server;
    auto client=server.client();
    std::ofstream("writer.lua")<<R"(local t=require("termen") t.on("ready",function(s) t.shared.set("seen",2) s:send("exit 37\r") end) return {})";
    EXPECT_EQ(Process(client+L" -c writer.lua -- cmd.exe /d /q").finish(),37u);
    Release release;
    Process peer(client+L" -T peer -o locked-title=true -- "+self+L" hold "+release.name);
    ASSERT_TRUE(window(L"peer",server.pid,4000,0));
    PipePeer pipe(server);
    fs::copy_file(fs::path(SCRIPT).parent_path()/"hosted_sessions.lua","sessions.lua");
    Process controller(client+L" -c sessions.lua -- cmd.exe /d /q");
    ASSERT_TRUE(window(L"peer",server.pid,4000,1));
    pipe.release();
    ASSERT_TRUE(peer.live() && controller.live());
    release.signal();
    EXPECT_EQ(peer.finish(),47u);
    EXPECT_EQ(controller.finish(),38u);
}

TEST_F(Hosted,command_output) {
    std::ofstream("large.lua") <<
        "local t=require('termen') for i=1,64 do t.stdout.write(string.rep('x',8192)) t.stderr.write(string.rep('y',8192)) end t.app.exit(37)";
    auto [code,out,err]=run_command(app+L" --pipe --stderr --lua large.lua",8000);
    ASSERT_EQ(code,37u);
    EXPECT_TRUE(out==string(524288,'x'));
    EXPECT_TRUE(err==string(524288,'y'))<<err.size();
}

TEST_F(Hosted,hosted_wire) {
    Server server;
    auto client=server.client();
    auto help=run_command(client+L" --lua --help");
    auto bad=run_command(client+L" -W foo -- cmd.exe");
    EXPECT_EQ(help.status,0u);
    EXPECT_TRUE(std::regex_search(help.out,std::regex("^Usage: termen .*--lua FILE")));
    EXPECT_EQ(bad.status,2u);
    EXPECT_NE(bad.err.find("Try 'termen --client --help'"),string::npos);

    Process wire(client+L" --pipe --stderr -E -- "+self+L" wire");
    ASSERT_EQ(read_pipe(wire.out,4000,'\xff'),"\xff");
    auto copy=std::async(std::launch::async,[&]{return read_pipe(wire.out,7000);});
    string data(131073,0);
    std::mt19937 random(42);
    for (auto& byte:data) byte=char(random());
    wire.send(data);
    EXPECT_EQ(wire.finish(),37u);
    EXPECT_TRUE(copy.get()==data);
    EXPECT_EQ(read_pipe(wire.err),"\xfe");

    auto probe=L"\""+(previous/L"windows_pty_contract.exe").wstring()+L"\"";
    fs::create_directory("tests");
    std::ofstream("empty.lua")<<"return {}";
    for (auto target:{app,client}) for (bool pipes:{true,false}) for (bool custom:{true,false}) {
        wstring flags=L" -c \""+(root/"empty.lua").wstring()+L"\"";
        if (custom) flags+=L" -D tests -W 55x12";
        if (pipes) flags+=L" --pipe --stderr";
        DWORD status=pipes?0x81234567u:target==app?0u:259u;
        wstring kind=pipes?L"pipes":L"console",grid=custom?L"custom":L"default";
        auto marker=(target==app?L"once-False-":L"once-True-")+kind+L"-"+grid;
        Process p(target+flags+L" -- "+probe+L" --exit-probe "+marker+L" "+kind+L" "+grid+L" "+to_wstring(status));
        auto result=p.collect(10000);
        EXPECT_EQ(result.status,status)<<marker;
        if (pipes) {
            EXPECT_EQ(result.out,string("\xff\0\x80",3));
            EXPECT_EQ(result.err,"diagnostic");
        }
    }
    require(SetEnvironmentVariableW(L"TERMOLE_PROBE_EXE",(previous/"termen.exe").c_str()));
    EXPECT_EQ(Process(probe+L" --direct-console").finish(10000),0u);
    EXPECT_EQ(Process(probe+L" --hosted-console "+to_wstring(server.pid)).finish(10000),0u);
}

TEST_F(Hosted,hosted_streams) {
    require(SetEnvironmentVariableW(L"TERMOLE_TEST_RELOAD_PID",(root/"reload.pid").c_str()));
    Server server;
    for (bool concurrent:{false,true}) {
        fs::remove("reload.pid");
        std::optional<PipePeer> peer;
        if (concurrent) peer.emplace(server);
        Process stream(server.client()+L" -dinfo -lnever -c \""+(previous/"stream.lua").wstring()+
                       L"\" -e \""+(previous/"process_reload_test.exe").wstring()+L"\" session");
        auto end=GetTickCount64()+20000;
        unique_handle child;
        while (stream.live() && GetTickCount64()<end) {
            DWORD pid;
            std::ifstream file("reload.pid",std::ios::binary);
            if (file>>pid && file.get()=='\n' && file.peek()==EOF) {
                child.reset(OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid));
                break;
            }
            Sleep(10);
        }
        ASSERT_TRUE(child);
        if (peer) {
            ASSERT_TRUE(peer->live() && WaitForSingleObject(child.get(),0)==WAIT_TIMEOUT);
            peer->release();
        }
        auto now=GetTickCount64();
        EXPECT_EQ(stream.finish(now<end?DWORD(end-now):0),43u)<<read_pipe(stream.err,1000);
        DWORD status;
        ASSERT_TRUE(GetExitCodeProcess(child.get(),&status));
        EXPECT_EQ(status,43u);
        EXPECT_TRUE(server.live());
    }
}

TEST_F(Hosted,hosted_io) {
    fs::copy_file(SCRIPT,L"托管 script.lua");
    Server server;
    const auto client=server.client(),pipe=client+L" --pipe -- "+self;
    std::deque<Process> peers;
    const auto title=L"TUI-"+to_wstring(GetCurrentProcessId())+L"-";
    for (int i=0;i<3;++i) {
        auto name=title+to_wstring(i);
        peers.emplace_back(client+L" --pipe --stderr -T "+name+
            L" --lua \"托管 script.lua\" -- \"中文 \\\""+name+L"\" "+to_wstring(37+i));
        ASSERT_TRUE(window(name,server.pid,3000) && peers[i].live());
    }
    Process timed(client+L" -o tweak.render-timer=both --pipe -- "+self+L" copy 39");
    EXPECT_TRUE(std::regex_match(read_pipe(timed.err,4000,'\n'),
        std::regex(R"(^termen: frame rendered in [0-9]+\.[0-9]{2} us\r?\n$)")));
    const string raw("\0\xffraw",5);
    timed.send(raw);
    auto response=timed.collect();
    EXPECT_EQ(response.status,39u);
    EXPECT_EQ(response.out,raw);
    Process blocked(pipe+L" blocked");
    auto task=descendants(blocked,1,4000);
    blocked.kill();
    blocked.finish();
    stopped(task,GetTickCount64()+4000);
    EXPECT_TRUE(read_pipe(blocked.err).empty());

    for (auto target:{app,client}) {
        for (auto data:{string{},string(65536,'\xff')+raw}) {
            Process echo(target+L" --pipe -- "+self+L" copy 39");
            echo.send(data);
            auto reply=echo.collect();
            EXPECT_EQ(reply.status,39u);
            EXPECT_TRUE(reply.out==data);
        }
        for (auto role:{L"writer",L"idle"}) {
            bool normal=wstring(role)==L"idle";
            Process caller(self+L" caller "+role+(target==app?L"":L" "+to_wstring(server.pid)));
            auto tree=descendants(caller,normal?3:2,8000);
            if (normal) {
                caller.in.reset();
                ASSERT_EQ(caller.finish(),12u);
            } else {
                ASSERT_EQ(WaitForSingleObject(tree.back().get(),100),WAIT_TIMEOUT);
                caller.kill();
            }
            stopped(tree,GetTickCount64()+5000);
        }
        ASSERT_TRUE(peers[0].live() && peers[1].live());
    }
    for (bool finish:{true,false}) {
        Process p(pipe+L" tree");
        auto tree=descendants(p,2,5000);
        if (finish) p.in.reset();
        else p.kill();
        auto status=p.finish();
        stopped(tree,GetTickCount64()+5000);
        if (finish) {
            DWORD code;
            ASSERT_TRUE(GetExitCodeProcess(tree.front().get(),&code));
            EXPECT_EQ(code,19u);
            EXPECT_EQ(status,19u);
        }
        ASSERT_TRUE(peers[0].live() && peers[1].live());
    }
    peers[2].kill();
    peers[2].finish();
    ASSERT_TRUE(window(title+L"2",0,2000));
    for (int i:{1,0}) {
        ASSERT_TRUE(window(title+to_wstring(i),server.pid,0));
        auto name="中文 \"TUI-"+to_string(GetCurrentProcessId())+"-"+to_string(i);
        auto text=string(16383,'a')+"中文🙂"+to_string(i)+string(50000,'b');
        peers[i].send(text);
        auto result=peers[i].collect();
        EXPECT_EQ(result.status,37u+i);
        EXPECT_TRUE(result.out==name+":"+text);
        EXPECT_EQ(result.err,"error-"+name);
    }
}
