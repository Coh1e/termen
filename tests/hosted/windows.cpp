#include "process.h"

TEST_F(Hosted,hosted_geometry) {
    Server server;
    fs::copy_file(SCRIPT,L"托管 script.lua");
    fs::copy_file(fs::path(SCRIPT).parent_path()/"../src/termen.ico",L"图标 test.ico");
    for (auto bad:{L"--center --x 0",L"--x 1.5",L"--y=2147483648",L"--x=",L"--icon=missing.ico",
                   L"--icon \"托管 script.lua\"",L"--icon=",L"--y",L"--icon"})
        EXPECT_EQ(run_command(app+L" --gui --no-config "+bad,3000).status,2u);
    for (auto flags:{L"",L"--center",L"-o center=true",L"--gui --center --close-on-exit"})
        EXPECT_EQ(run_command(app+L" --no-config "+flags+L" -- cmd.exe /d /q /c exit 47",5000).status,47u);
    struct Point { int x,y; const wchar_t* flags; };
    for (auto point:{Point{90,120,L"--icon \"图标 test.ico\" --x 90 --y 120"},
                     Point{-12,INT_MIN,L"\"--icon=图标 test.ico\" --x=-12"},
                     Point{INT_MIN,0,L"\"--icon=图标 test.ico\" --y=0"}}) {
        Process p(app+L" --columns 40 --rows 12 -T applet -o locked-title=true "+
                  point.flags+L" -- cmd.exe /d /q",Streams::none);
        ASSERT_TRUE(applet(p.pid,point.x,point.y) && p.live());
    }
    std::ofstream("geometry.lua")<<R"lua(return { main = { initial_window_size_pixels = '643x359', initial_window_mode = 'windowed' }, colors = { search_box_match = 'ffffff 127456', search_box_no_match = 'ffffff ab2345' }, key_bindings = { search_start = 'F5', maximize = 'F6', fullscreen = 'F7', minimize = 'F9' } })lua";
    // Compare real client areas after overriding a single dimension.
    auto area=[&](wstring flags) {
        Process p(app+L" -c geometry.lua -T AxisProbe -o locked-title=true -dinfo -lnever "+
                  flags+L" -- cmd.exe /d /q");
        auto line=read_pipe(p.err,3000,'\n');
        RECT r{};
        if (line.find("terminal started")==string::npos ||
            !GetClientRect(FindWindowW(L"TermenCGui",L"AxisProbe"),&r))
            throw std::runtime_error("missing axis probe window");
        return std::pair{r.right,r.bottom};
    };
    EXPECT_EQ(area(L"--rows 17"),area(L"-W 80x17"));
    EXPECT_EQ(area(L"--columns 61"),area(L"-W 61x24"));
    for (auto target:{app,server.client()}) {
        for (auto bad:{L" -H --pipe -- cmd.exe",L" --pipe --hold -- cmd.exe",
                       L" --hold --lua missing.lua",L" -H --check-config"})
            EXPECT_EQ(run_command(target+bad,3000).status,2u);
        for (DWORD status:{0u,1u,47u}) {
            const wstring size=status==1 ? L" -W 66x17" : status==47 ? L" -w 640x360" : L"";
            Process held(target+size+(status?L" -H":L" --hold")+L" -o locked-title=true -o key-bindings.quit=F9 -c \""+
                (fs::path(SCRIPT).parent_path()/"held_output.lua").wstring()+
                L"\" -- cmd.exe /d /q /c echo retained-output&exit "+to_wstring(status));
            auto owner=target==app?held.pid:server.pid;
            ready(owner,"held-output",VK_F8);
            ready(owner,"interactive-output",VK_F9);
            EXPECT_EQ(held.finish(3000),status);
        }
        for (bool pipe:{false,true}) for (string mode:{"normal","maximized","fullscreen"}) {
            auto title=mode+to_string(pipe)+to_string(target==app);
            wstring name(title.begin(),title.end());
            auto flags=target+L" -c geometry.lua -T "+name+L" -o locked-title=true -dinfo -lnever";
            if (mode=="normal") flags+=L" -a Termen.Geometry";
            if (mode=="maximized") {
                flags+=pipe?L" --app-id=Termen.Geometry":L" --app-id Termen.Geometry";
                flags+=L" -w 671x373 -F --maximized";
            }
            if (mode=="fullscreen") {
                flags+=pipe?L" --class=Termen.Geometry":L" --class Termen.Geometry";
                flags+=L" --window-size-pixels=671x373 -m --fullscreen";
            }
            if (pipe) flags+=L" --pipe";
            Process p(flags+L" -- cmd.exe /d /q");
            // ShowWindow precedes focus and shortcut setup. Use the application's
            // startup diagnostic before driving the first keyboard transition.
            auto line=read_pipe(p.err,3000,'\n');
            ASSERT_NE(line.find(pipe?"pipe started":"terminal started"),string::npos)<<line;
            auto owner=target==app?p.pid:server.pid;
            ASSERT_EQ(geometry(owner,title.c_str(),mode),0)<<title;
            p.finish(10000);
            EXPECT_FALSE(FindWindowW(L"TermenCGui",name.c_str()))<<title;
        }
    }
}

TEST_F(Hosted,hosted_controller) {
    fs::create_directory("src");
    fs::create_directory("tests");
    fs::copy_file(fs::path(SCRIPT).parent_path()/"hosted/control.lua","control.lua");
    require(SetEnvironmentVariableW(L"TERMOLE_CONTROL",self.c_str()));
    Server server;
    auto client=server.client();
    Process shell(client+L" -D src -T shell-control -o locked-title=yes -o "
                  L"\"environment.TERMOLE_CHILD_MARK=from peer\" -- cmd.exe /d /q");
    Process pipe(client+L" -D src -T pipe-control -o locked-title=yes --pipe -- "+self+L" leaf");
    ready(server.pid,"shell-control");
    ready(server.pid,"pipe-control");
    Process control(client+L" -c control.lua -- cmd.exe /d /q");
    HWND w{};
    try { w=ready(server.pid,"controller-ok",0,false,10000); }
    catch (...) { ADD_FAILURE()<<read_pipe(control.err,500,'\n'); throw; }
    EXPECT_EQ(shell.finish(10000),43u);
    EXPECT_EQ(pipe.finish(10000),130u);
    ASSERT_TRUE(PostMessageW(w,WM_CLOSE,0,0));
    EXPECT_EQ(control.finish(),130u)<<read_pipe(control.err);
    EXPECT_TRUE(server.live());
    EXPECT_EQ(read_pipe(control.err),"");
}

TEST_F(Hosted,hosted_links) {
    fs::copy_file(previous/"hosted_process.exe",L"命令 探针.exe");
    std::ofstream("url launch.txt")<<"";
    std::ofstream("deny.lua")<<"require('termen').app.exit(1)";
    const string launch=R"lua(local c = { tui = { url = 'deny.lua' }, key_bindings = { regex_launch = { '[issue] F8 F9', '[hash] F10' } }, ['regex:issue'] = { regex = 'id:([A-Z]+ [0-9]+)', launch = '"命令 探针.exe" sink "url launch.txt" issue ${match}' }, ['regex:hash'] = { regex = 'rev:([0-9a-f]+)', launch = '"命令 探针.exe" sink "url launch.txt" hash ${match}' }, url = { launch = '"命令 探针.exe" sink "url launch.txt" ${url}' } })lua";
    std::ofstream("links.lua")<<launch<<" return c";
    Process p(app+L" --hold -c links.lua -o key-bindings.show-urls-launch=F6 "
                  L"-o key-bindings.show-urls-persistent=F7 -- \"命令 探针.exe\" source");
    auto w=ready(p.pid,"url-launch-ready",0,false,5000);
    auto view=FindWindowExW(w,nullptr,L"TermenViewWindow",nullptr);
    auto layout=GetKeyboardLayout(GetWindowThreadProcessId(view,nullptr));
    int symbol=-1;
    char letter=0;
    for (char c:string(".,;/-=[]")) {
        symbol=VkKeyScanExW(c,layout);
        if (symbol>=0 && symbol<=255) { letter=c; break; }
    }
    ASSERT_NE(letter,0);
    auto post=[&](UINT msg,WPARAM value,LPARAM bits) {
        DWORD owner=0;
        GetWindowThreadProcessId(view,&owner);
        require(owner==p.pid && PostMessageW(view,msg,value,bits));
    };
    auto key=[&](int vk) {
        LPARAM bits=1|((MapVirtualKeyExW(vk,0,layout)&255)<<16);
        post(WM_KEYDOWN,vk,bits);
        post(WM_KEYUP,vk,bits|0xc0000000);
    };
    for (int i=0;i<9;++i) {
        SCOPED_TRACE(i);
        if (i==1 || i==3) {
            std::ofstream("links.lua")<<(i==1?"return {url={launch='invalid.exe'}}":launch+" c.url.label_letters='"+letter+"äé' return c");
            EXPECT_EQ(Process(app+L" reload "+to_wstring(p.pid)).finish(),DWORD(i==1));
            if (i==1) {
                EXPECT_NE(read_pipe(p.err,3000,'\n').find("url.launch"),string::npos);
                std::ofstream("links.lua")<<launch<<" return c";
            }
        }
        if (i<2) { key(VK_F6); key('S'); }
        else if (i==2) {
            post(WM_LBUTTONDOWN,13,MAKELPARAM(20,12));
            post(WM_LBUTTONUP,0,MAKELPARAM(20,12));
        } else {
            if (i==3) key(VK_F7);
            if (i==5) key(VK_ESCAPE);
            if (i>=5) key(i==8?VK_F8:VK_F8+i-5);
            key(symbol);
        }
        // Let the label key generate WM_CHAR before sending confirmation input.
        Sleep(100);
        if (!i) {
            post(WM_LBUTTONDOWN,1,MAKELPARAM(24,24));
            post(WM_LBUTTONUP,0,MAKELPARAM(24,24));
            post(WM_CHAR,'Q',1);
        }
        string expected=i==0 || i==5?"":i==7?"hash:dead":i>=6?"issue:AB 42":uri;
        if (!expected.empty()) key(i%2?VK_RIGHT:VK_TAB);
        key(i==5?VK_ESCAPE:VK_RETURN);
        // Cancellation has no launch record. The view polls the dialog every 33 ms.
        if (expected.empty()) Sleep(100);
        if (!i) {
            post(WM_CHAR,'!',1);
            EXPECT_EQ(FindWindowExW(ready(p.pid,"prompt-input-isolated"),nullptr,L"TermenViewWindow",nullptr),view);
        }
        if (!expected.empty())
            EXPECT_EQ(read_pipe(p.err,5000,'\n'),"termen: pipe process exited (23)\n");
        std::ifstream result("url launch.txt",std::ios::binary);
        EXPECT_EQ(string(std::istreambuf_iterator<char>(result),{}),expected);
        result.close();
        std::ofstream("url launch.txt")<<"";
    }
    ASSERT_TRUE(PostMessageW(w,WM_CLOSE,0,0));
    EXPECT_EQ(p.finish(),0u);
}

// The CLI accepts 1000 rows. The selected font makes the client too tall.
TEST_F(Hosted,oversize_grid) {
    auto p=run_command(app+L" -c \""+(previous/"large-grid.lua").wstring()+
              L"\" -W 80x1000 -e cmd.exe /d /c echo started>marker",10000);
    EXPECT_EQ(p.status,1u);
    EXPECT_FALSE(fs::exists("marker"));
    EXPECT_NE(p.err.find("invalid initial client size"),string::npos);
}
