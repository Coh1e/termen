#include "process.h"

#include <regex>
void reload(wstring id,DWORD status,string reason="") {
    auto p=run_command(app+L" reload "+id,12000);
    EXPECT_EQ(p.status,status);
    if (!reason.empty()) EXPECT_EQ(p.err,"termen: "+reason+"\n");
    else if (!status) EXPECT_EQ(p.err,"");
}

TEST_F(Hosted,hosted_atomic) {
    Server server;
    Release release;
    auto id=to_wstring(server.pid),client=server.client(),hold=L" -- "+self+L" hold "+release.name;
    for (auto bad:{L"0",L"1.2",L"-3",L"4294967296",L"1 2"}) reload(bad,2);
    reload(id,1,"WindowNotFound");
    Process plain(client+L" -dinfo -lnever"+hold);
    ASSERT_EQ(read_pipe(plain.err,3000,'\n'),"termen: terminal started\n");
    reload(id,1,"NoConfigSource");
    auto dir=fs::path(SCRIPT).parent_path();
    string prefix="atomic-"+to_string(server.pid)+"-";
    auto config=[&](string key,int version) {
        auto title=key=="b"?"awaiting-peer":prefix+key+"-"+to_string(version);
        std::ofstream(key+"-settings.lua")<<"return {font='Consolas:pixelsize="<<14+version*2
            <<"',locked_title=true,title='"<<title<<"'}";
    };
    auto script=[&](string key) {
        std::ofstream(key+".lua")<<"local writer,prefix="<<(key=="a"?"true":"false")<<",'"
            <<prefix<<"b-';\n"<<std::ifstream(dir/"hosted_shared.lua").rdbuf();
    };
    std::deque<Process> peers;
    for (string key:{"a","b"}) {
        config(key,1);
        script(key);
        wstring name(key.begin(),key.end());
        peers.emplace_back(client+L" -c "+name+L".lua"+hold);
        ready(server.pid,prefix+key+"-1");
    }
    auto rejected=[&](Process& peer,string reason) {
        reload(id,1,"ReloadFailed");
        auto line=read_pipe(peer.err,3000,'\n');
        if (reason!="FontMetrics") EXPECT_TRUE(line.starts_with("termen: Lua:") && line.find(reason)!=string::npos)<<line;
        else EXPECT_EQ(line,"termen: reload failed ("+reason+")\n");
        ready(server.pid,prefix+"a-1");
        ready(server.pid,prefix+"b-1");
    };
    for (string key:{"a","b"}) {
        config("a",2);
        config("b",2);
        std::ofstream(key+"-settings.lua")<<"[main";
        rejected(peers[key=="a"?0:1],"unexpected symbol");
    }
    std::ofstream("b-settings.lua")<<"return { main = { unknown_key = true } }";
    rejected(peers[1],"main.unknown-key");
    std::ofstream("b-settings.lua")<<"return { url = { launch = 'invalid.exe' } }";
    rejected(peers[1],"url.launch");
    std::ofstream("b-settings.lua")<<"return { main = { letter_spacing = 32767 } }";
    rejected(peers[1],"FontMetrics");
    config("b",2);
    HWND writer=ready(server.pid,prefix+"a-1");
    std::ifstream cases(dir/"hosted_rejections.txt");
    ASSERT_TRUE(cases && cases.peek()!=EOF);
    for (string row;std::getline(cases,row);) {
        auto split=row.find('|');
        ASSERT_NE(split,string::npos);
        std::ofstream("a.lua")<<row.substr(split+1);
        rejected(peers[0],row.substr(0,split));
    }
    script("a");
    EXPECT_EQ(ready(server.pid,prefix+"a-1",VK_F8),writer);
    EXPECT_EQ(ready(server.pid,prefix+"b-resumed-1",VK_F7),writer);
    EXPECT_NE(read_pipe(peers[0].err,4000,'\n').find("Lua execution timed out"),string::npos);
    ready(server.pid,prefix+"b-1");
    Process resumed(client+L" -c \""+(dir/"hosted_resume.lua").wstring()+L"\" -- cmd.exe /d /q");
    EXPECT_EQ(resumed.finish(),48u);
    EXPECT_EQ(ready(server.pid,prefix+"b-resumed-1",VK_F9),writer);
    ready(server.pid,prefix+"b-peer-4");
    reload(id,0);
    EXPECT_EQ(ready(server.pid,prefix+"a-2"),writer);
    ready(server.pid,prefix+"b-2");
    EXPECT_TRUE(plain.live());

    const char* body="local t=require('termen') t.on('ready',function() t.set('main.title','initial') end) "
                     "t.on('reload',function() t.set('main.title','loaded') end) return {}";
    std::ofstream("atomic.lua")<<body;
    Process solo(app+L" -c atomic.lua -o locked-title=true"+hold);
    ready(solo.pid,"initial");
    std::ofstream("atomic.lua")<<"error('bad reload')";
    reload(to_wstring(solo.pid),1,"ReloadFailed");
    ready(solo.pid,"initial");
    std::ofstream("atomic.lua")<<body;
    reload(to_wstring(solo.pid),0);
    ready(solo.pid,"loaded");

    std::ofstream("named.lua")<<"return { main = { locked_title = true, title = 'named-first' } }";
    Process named(app+L" --gui --close-on-exit -c named.lua"+hold);
    auto window=ready(named.pid,"named-first");
    std::ofstream("named.lua")<<"return { main = { title = 123 } }";
    reload(to_wstring(named.pid),1,"ReloadFailed");
    EXPECT_EQ(ready(named.pid,"named-first"),window);
    std::ofstream("named.lua")<<"return { main = { locked_title = true, title = 'named-second' } }";
    reload(to_wstring(named.pid),0);
    EXPECT_EQ(ready(named.pid,"named-second"),window);
    release.signal();
    EXPECT_EQ(named.finish(),47u);
    for (auto p:{&plain,&peers[0],&peers[1],&solo}) EXPECT_EQ(p->finish(),47u);
    std::ofstream("verify.lua")<<R"(local t=require("termen") t.on("ready",function(s) s:send(t.shared.get("seen")==2 and "exit 38\r" or "exit 77\r") end) return {})";
    EXPECT_EQ(Process(client+L" -c verify.lua -- cmd.exe /d /q").finish(),38u);
}

TEST_F(Hosted,hosted_discovery) {
    Server server;
    auto id=to_wstring(server.pid), client=server.client();
    const auto config="termen/init.lua";
    fs::create_directory("termen");
    fs::create_directories("client/termen");
    std::ofstream("client/termen/init.lua")<<"broken = [";
    std::ofstream(config)<<"return { main = { locked_title = true, title = 'discovery' } }";
    require(SetEnvironmentVariableW(L"XDG_CONFIG_HOME",(root/"client").c_str()));
    Release release;
    Process discovery(client+L" -E -- "+self+L" profile "+release.name);
    require(SetEnvironmentVariableW(L"XDG_CONFIG_HOME",root.c_str()));
    auto original=ready(server.pid,"discovery");
    ASSERT_TRUE(discovery.live());
    fs::remove(config);
    reload(id,1,"ReloadFailed");
    EXPECT_EQ(ready(server.pid,"discovery"),original);
    std::ofstream(config)<<"return { main = { locked_title = true, title = 'updated' } }";
    reload(id,0);
    EXPECT_EQ(ready(server.pid,"updated"),original);
    release.signal();
    EXPECT_EQ(discovery.finish(),37u);

    Process fixed(client+L" -T identity --class Termen.Geometry -o locked-title=true"
                         L" -o key-bindings.quit=F9 -- cmd.exe /d /q");
    auto before=ready(server.pid,"identity",0,true);
    std::ofstream(config)<<"return { main = { title = 'from-file', app_id = 'Termen.FromFile' } }";
    reload(id,0);
    EXPECT_EQ(ready(server.pid,"identity",0,true),before);
    ready(server.pid,"identity",VK_F9);
    EXPECT_EQ(fixed.finish(),130u);
    fs::remove(config);

    fs::copy_file(fs::path(SCRIPT).parent_path()/"hosted_gate.lua","gate.lua");
    std::ofstream("release")<<"wait";
    Process pending(client+L" -c gate.lua -- cmd.exe /d /c echo unexpected>orphan");
    wait_file("waiting");
    ASSERT_TRUE(pending.live());
    Process sibling(client+L" -- cmd.exe /d /c exit 23");
    EXPECT_EQ(sibling.finish(3000),23u);
    ASSERT_TRUE(pending.live());
    pending.kill();
    pending.finish();
    std::ofstream("release")<<"go";
    wait_file("released");
    std::ofstream("visual.lua")<<"return {  }";
    Process visual(client+L" -c visual.lua -T IPC -W 80x24 -- "+self+L" visual");
    EXPECT_EQ(::visual(server.pid,"IPC"),0);
    EXPECT_EQ(visual.finish(),7u);
    EXPECT_FALSE(fs::exists("orphan"));
}

TEST_F(Hosted,hosted_settings) {
    require(SetEnvironmentVariableW(L"TERMOLE_CLIENT_MARK",L"server"));
    require(SetEnvironmentVariableW(L"TERMOLE_SERVER_ONLY",L"yes"));
    Server server;
    require(SetEnvironmentVariableW(L"TERMOLE_CLIENT_MARK",L"第一=one"));
    require(SetEnvironmentVariableW(L"TERMOLE_SERVER_ONLY",nullptr));
    require(SetEnvironmentVariableW(L"TERMOLE_OVERRIDE",L"client"));
    require(SetEnvironmentVariableW(L"TERMOLE_EMPTY",L"nonempty"));
    auto client=server.client();
    auto run=[](wstring command,DWORD status,DWORD ms=5000) {
        auto p=run_command(std::move(command),ms);
        EXPECT_EQ(p.status,status);
        EXPECT_EQ(p.out,"");
        return p.err;
    };
    auto work=root/L"目录 space";
    fs::create_directory(work);
    fs::current_path(work);
    std::ofstream("marker")<<"ok";
    std::ofstream("login.lua")<<"return { main = { login_shell = true } }";
    auto login=(previous/L"login probe.exe").wstring();
    for (wstring flags:{L" --",L" -c login.lua --",L" -L -e",L" --login-shell --",L" --login-shell --pipe --"}) {
        std::ofstream("login.result")<<"missing";
        run(client+L" --env \"TERMOLE_TEST_IMAGE="+login+L"\""+flags+L" \""+login+LR"(" "中文 a" "" a\"b tail\)",0);
        string result;
        std::getline(std::ifstream("login.result"),result);
        EXPECT_EQ(result,flags==L" --" || flags.find(L"--pipe")!=wstring::npos?"regular":"login");
    }
    std::ofstream(L"配置=a.lua")<<"return { environment = { TERMOLE_PATH_MARK = 'config' } }";
    fs::create_directory("sub=dir");
    std::ofstream("sub=dir/inside")<<"ok";
    std::ofstream("relative.lua")<<"return { main = { working_directory = 'sub=dir' } }";
    for (wstring flags:{L"",L" -c relative.lua",L" --override=working-directory=sub=dir"})
        run(client+flags+L" -- cmd.exe /d /c if exist "+(flags.empty()?L"marker":L"inside")+L" exit 39",39);
    for (auto target:{client,app})
        run(target+LR"( --config=配置=a.lua --working-directory=sub=dir --override=term=overridden --term=term-client -- cmd.exe /d /c "if exist inside if \"%TERM%\"==\"term-client\" if \"%TERMOLE_PATH_MARK%\"==\"config\" exit 38")",38);
    std::ofstream("cwd.cmd")<<"@exit /b 42";
    fs::current_path(root);
    fs::create_directory("scripts");
    std::ofstream("scripts/phase")<<"initial";
    std::ofstream("scripts/init.lua")<<"assert(not loaded) loaded=true return true";
    std::deque<Process> clients;
    for (int code:{43,44,45}) {
        auto project=root/("project "+to_string(code));
        fs::create_directory(project);
        std::ofstream(project/"cwd.cmd")<<"@exit /b "<<code;
        std::ofstream(project/"init.lua")<<"error('unexpected project script')";
        std::ofstream("scripts/"+to_string(code)+".lua")
            <<R"(require("termen").module.load("./INIT.lua") local command,expected={"cmd.exe","/d","/c",".\\cwd.cmd"},)"<<code<<";"
            <<std::ifstream(fs::path(SCRIPT).parent_path()/"hosted_directory.lua").rdbuf();
        fs::current_path(project);
        clients.emplace_back((code==45?app:client)+(code==44?L" -E":L"")+L" -c ../scripts/"+
                             to_wstring(code)+L".lua -- cmd.exe /d /q");
        fs::current_path(root);
    }
    for (int code:{43,44,45}) EXPECT_EQ(clients[code-43].finish(6000),DWORD(code));
    string phase;
    std::getline(std::ifstream("scripts/phase"),phase);
    EXPECT_EQ(phase,"committed");

    EXPECT_EQ(run(app+L" -dinfo -C -o title=1024 --override=locked-title=true",0,3000),"termen: configuration valid\n");
    EXPECT_EQ(run(app+L" -dinfo -C -lalways",0,4000),"\033[36mtermen:\033[0m configuration valid\n");
    EXPECT_EQ(run(app+L" --log-level info --log-colorize=always --client "+to_wstring(server.pid)+
                  L" -- cmd.exe /d /c exit 27",27,4000),"\033[36mtermen:\033[0m terminal started\n");
    EXPECT_EQ(run(client+L" -dinfo -lalways -lnever -- cmd.exe /d /c exit 28",28,4000),"termen: terminal started\n");
    std::ofstream("broken.lua")<<"[main";
    for (wstring flags:{L"-lnever -lalways",L"-lalways -l",L"-lalways -lnever"}) {
        auto error=run(app+L" -C -c broken.lua -derror "+flags,230,3000);
        string prefix=flags.ends_with(L"-lalways")?"\033[31mtermen:\033[0m ":"termen: ";
        EXPECT_TRUE(error.starts_with(prefix) && std::regex_match(error.substr(prefix.size()),
            std::regex("Lua: [^\r\n\033]+\n")))<<error;
    }
    EXPECT_EQ(run(app+L" --log-level=none -C -o locked-title=invalid",230,3000),"");
    EXPECT_EQ(run(client+LR"( -D "目录 space" -d info -o environment.HOSTED_TEST=base --env HOSTED_TEST=value --override locked-title=yes -- cmd.exe /d /c "if exist marker if \"%HOSTED_TEST%\"==\"value\" exit 19")",19),"termen: terminal started\n");
    Release release;
    run(client+L" -E -N -D \"目录 space\" -- "+self+L" detached "+release.name,0,4000);
    std::ofstream("settings.lua")<<"local c={environment={termole_override='config',TERMOLE_FROM_SCRIPT='base',"
        "TERMOLE_FROM_CLI='base',TERMOLE_EMPTY='',TERMOLE_VALUE='中文=a=b'}} "
        "c.environment.TERMOLE_FROM_SCRIPT='script' c.environment.TERMOLE_FROM_CLI='script' return c";
    for (bool forward:{true,false})
        run(client+(forward?L" --client-environment":L"")+
            L" -c settings.lua --env TERMOLE_FROM_CLI=cli -- "+self+
            (forward?L" forwarded":L" inherited"),37);
    release.signal();
    for (int n=0;n<150 && !fs::exists(work/"finished");++n) Sleep(30);
    EXPECT_TRUE(fs::exists(work/"finished"));
    EXPECT_NE(Process(client+L" --no-wait -- missing-termen-18b77.exe").finish(3000),0u);
    for (auto flags:{L" -e",L" -N --pipe -- cmd.exe /d /c exit 0"})
        EXPECT_NE(run(client+flags,2,3000).find("Try 'termen --client --help'"),string::npos);
    EXPECT_EQ(run(client+L" -- cmd.exe /d /c exit 2",2),"");
}
