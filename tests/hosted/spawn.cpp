#include "process.h"
#include "common/win_command.h"

namespace {
DWORD owner(HWND w) {
    DWORD pid=0;
    if (w) GetWindowThreadProcessId(w,&pid);
    return pid;
}

HWND find(const char* title) {
    for (int i=0;i<500;++i) {
        if (auto w=FindWindowA("TermenCGui",title)) return w;
        Sleep(20);
    }
    throw std::runtime_error(string("missing window ")+title);
}

struct View {
    HWND w;
    DWORD pid;
    void post(UINT msg,WPARAM key=0,LPARAM bits=0) const {
        auto v=FindWindowExW(w,nullptr,L"TermenViewWindow",nullptr);
        require(pid && owner(v)==pid && PostMessageW(v,msg,key,bits));
    }
    void key(int vk,int scan=0) const {
        LPARAM bits=1|(scan<<16);
        post(WM_KEYDOWN,vk,bits);
        post(WM_KEYUP,vk,bits|0xc0000000);
    }
};

struct Spawn : Hosted {
    fs::path tool=previous/"hosted_console.exe";
    wstring probe=L"\""+tool.wstring()+L"\"";
    void SetUp() override {
        Hosted::SetUp();
        if (HasFatalFailure()) return;
        fs::create_directory("src");
        fs::create_directory("tests");
    }
};

TEST_F(Spawn,resize) {
    Server server;
    const string listener=R"lua(local t=require("termen")
local count=0
t.keymap.set("F9", function() error("staged shortcut") end)
t.on("commandEnd", function(s,e)
    local rows = tag=="new" and 4 or count+1
    local marks = ""
    for y=0,rows-1 do
        local x=y>=2 and 4 or 2
        s:select(x,y,x,y)
        marks=marks..s:selection()
    end
    s:select()
    count=count+1
    s:send(tag..count..":"..(e.exit_code or "null")..marks)
end)
return {})lua";
    std::ofstream("base.lua")<<"return {initial_color_theme='dark', key_bindings={reload_config='F6'}}";
    std::ofstream("theme.lua")<<"return {initial_color_theme='light',csd={color='123456',"
        "button_color='abcdef',border_color='112233',double_click_to_maximize=false}}";
    std::ofstream("shell.lua")<<"local tag='old';"<<listener;
    Process p(server.client()+L" -W 47x13 -c shell.lua -o \"main.include=['"+(root/"base.lua").wstring()+
        L"', '"+(root/"theme.lua").wstring()+L"']\" -o key-bindings.color-theme-toggle=F8 -- "+probe+L" resize");
    HWND w=find("visibility-ready");
    ASSERT_EQ(owner(w),server.pid);
    View view{w,server.pid};
    RECT before{},after{};
    ASSERT_TRUE(GetClientRect(w,&before));
    ASSERT_FALSE(IsZoomed(w));
    ASSERT_TRUE(SendMessageTimeoutW(w,WM_NCLBUTTONDBLCLK,HTCAPTION,0,SMTO_ABORTIFHUNG,1000,nullptr));
    ASSERT_FALSE(IsZoomed(w));
    view.post(WM_CHAR,'v',1);
    ASSERT_EQ(find("visibility-minimize"),w);
    ShowWindowAsync(w,SW_MINIMIZE);
    ASSERT_EQ(find("visibility-restore"),w);
    ShowWindowAsync(w,SW_RESTORE);
    ASSERT_EQ(find("theme-reload-ready"),w);
    const string dark="local c={initial_color_theme='dark',csd={preferred='none'},tweak={grapheme_width_method='wcswidth'}}";
    std::ofstream("shell.lua")<<"local tag='new';"<<listener;
    std::ofstream("theme.lua")<<dark<<" c.unknown_key=true return c";
    EXPECT_EQ(Process(app+L" reload "+to_wstring(server.pid)).finish(),1u);
    ASSERT_TRUE(GetWindowLongW(w,GWL_STYLE)&WS_CAPTION);
    view.post(WM_CHAR,'v',1);
    ASSERT_EQ(find("theme-retry-ready"),w);
    std::ofstream("theme.lua")<<dark<<" return c";
    view.key(VK_F6);
    ASSERT_EQ(find("theme-toggle-ready"),w);
    ASSERT_TRUE(GetWindowRect(w,&after));
    EXPECT_EQ(after.right-after.left,before.right);
    EXPECT_EQ(after.bottom-after.top,before.bottom);
    EXPECT_EQ(GetWindowLongW(w,GWL_STYLE)&0xc40000,0);
    view.key(VK_F8);
    ASSERT_EQ(find("size-probe-ready"),w);
    ASSERT_TRUE(SetWindowPos(w,nullptr,0,0,before.right+129,before.bottom+85,22));
    EXPECT_EQ(p.finish(10000),42u);
}

TEST_F(Spawn,keypad) {
    Server server;
    Process p(server.client()+LR"( -o text-bindings.a=Return -o text-bindings.b=KP_Enter -o text-bindings.c=Left -o text-bindings.d=KP_Left -o text-bindings.e=KP_7 -o text-bindings.f=semicolon -o text-bindings.g=quoteleft -o text-bindings.h=quoteright -o text-bindings.i=R1 -o "text-bindings.中文\x00\x1b[A=F10 L1" -o "mouse-bindings.noop=BTN_SIDE BTN_EXTRA" -- )"+probe+L" keypad");
    View view{find("wheel-probe-ready"),server.pid};
    POINT point{1,1};
    ASSERT_TRUE(ClientToScreen(FindWindowExW(view.w,nullptr,L"TermenViewWindow",nullptr),&point));
    auto wheel=[&](int delta,char label) {
        view.post(WM_MOUSEWHEEL,MAKEWPARAM(0,delta),MAKELPARAM(point.x,point.y));
        view.post(WM_CHAR,label,1);
    };
    wheel(39,'a');
    wheel(1,'b');
    wheel(-40,'c');
    for (auto title:{"wheel-disabled","wheel-application"}) {
        ASSERT_EQ(find(title),view.w);
        wheel(40,'d');
        wheel(-40,'e');
    }
    ASSERT_EQ(find("keypad-probe-ready"),view.w);
    for (char c:string("ghi")) wheel(40,c);
    const std::pair<int,int> keys[]={{13,0x1c},{13,0x11c},{37,0x14b},{37,0x4b},{0x67,0x47},
        {0xba,0x27},{0xc0,0x29},{0xde,0x28},{0x84,0x6d},{0x61,0x4f},{0x79,0x44},{0x7a,0x57},
        {0x7c,0x64},{0x7e,0x66},{0x87,0x76}};
    for (auto [vk,scan]:keys) view.key(vk,scan);
    for (int flags:{65536,65540,131072,131076}) {
        view.post(WM_XBUTTONDOWN,flags);
        view.post(WM_XBUTTONUP,flags);
    }
    view.post(WM_LBUTTONDOWN);
    view.post(WM_RBUTTONDOWN);
    view.post(WM_CANCELMODE);
    view.post(WM_CHAR,'!',1);
    view.post(WM_LBUTTONUP);
    view.post(WM_RBUTTONUP);
    view.post(WM_SYSCHAR,'x',0x20000001);
    ASSERT_EQ(find("kitty-probe-ready"),view.w);
    view.post(WM_IME_STARTCOMPOSITION);
    view.post(WM_KEYUP,16,0xc0360001);
    view.post(WM_KEYUP,17,0xc01d0001);
    view.post(WM_IME_ENDCOMPOSITION);
    auto repeat=[&](int key,int scan) {
        view.post(WM_KEYDOWN,key,scan);
        view.post(WM_KEYDOWN,key,scan|0x40000000);
        view.post(WM_KEYUP,key,scan|0xc0000000);
    };
    repeat(32,0x00390001);
    view.post(WM_KEYUP,0x5d,0xc15d0001);
    view.post(WM_KEYUP,0xb0,0xc1190001);
    repeat(0x87,0x00760001);
    view.post(WM_CHAR,'!',1);
    EXPECT_EQ(p.finish(10000),43u);
}

using termole::win::quote_argument;

TEST_F(Spawn,ownership) {
    Server server;
    for (auto target:{app,server.client()}) {
        bool hosted=target!=app;
        Process p(target+L" -D src -o "+quote_argument(L"shell="+probe+L" spawn")+
            L" -o key-bindings.spawn-terminal=F6 -o key-bindings.quit=F8 -- "+probe+
            L" spawn "+(hosted?quote_argument((root/"tests").generic_wstring()):L"-"));
        View parent{find("spawn-source-ready"),hosted?server.pid:p.pid};
        parent.key(VK_F6);
        HWND w=find(hosted?"spawn-tests":"spawn-src");
        ASSERT_NE(w,parent.w);
        View child{w,owner(w)};
        EXPECT_EQ(child.pid==parent.pid,hosted);
        child.key(VK_F8);
        for (int i=0;i<500 && owner(w);++i) Sleep(20);
        EXPECT_FALSE(owner(w));
        ASSERT_TRUE(p.live());
        ASSERT_EQ(find("spawn-source-ready"),parent.w);
        parent.key(VK_F8);
        EXPECT_EQ(p.finish(10000),130u);
        EXPECT_FALSE(owner(parent.w));
        EXPECT_TRUE(server.live());
    }
}

bool sixel(View window) {
    auto view=FindWindowExW(window.w,nullptr,L"TermenViewWindow",nullptr);
    if (owner(view)!=window.pid) return false;
    HDC dc=GetDC(view),target=CreateCompatibleDC(dc);
    auto bitmap=CreateCompatibleBitmap(dc,128,64);
    auto old=SelectObject(target,bitmap);
    bool ok=false;
    if (PrintWindow(view,target,3)) {
        for (int y=0;y<64;++y) {
            if (GetPixel(target,40,y)==0xff0000 && GetPixel(target,90,y)==0x0000ff) {
                ok=GetPixel(target,124,y)==0x00ff00;
                break;
            }
        }
    }
    SelectObject(target,old);
    DeleteObject(bitmap);
    DeleteDC(target);
    ReleaseDC(view,dc);
    return ok;
}

void snapshot(Process& p,fs::path path,string expected) {
    EXPECT_EQ(read_pipe(p.err,5000,'\n'),"termen: pipe process exited (23)\n");
    std::ifstream file(path,std::ios::binary);
    EXPECT_EQ(string(std::istreambuf_iterator<char>(file),{}),expected);
}

TEST_F(Spawn,held) {
    Server server;
    auto sink=[&](wstring name){return L"["+probe+L" sink "+quote_argument((root/name).wstring())+L"]";};
    auto a=sink(L"first"),b=sink(L"second");
    auto config=L"return {colors={foreground='00ff00',background='000000'},key_bindings={pipe_visible={ [=["+
        b+L" F7]=],[=["+a+L" F8 F9]=]}},mouse_bindings={pipe_visible={ [=["+a+
        L" BTN_EXTRA]=],[=["+b+L" BTN_EXTRA-2]=]}}}";
    auto utf8=fs::path(config).u8string();
    std::ofstream("pipes.lua")<<reinterpret_cast<const char*>(utf8.c_str());
    auto overrides=L"key-bindings.pipe-visible=['''"+a+L" F7''','''"+b+L" F8 F9''']";
    Process held(server.client()+L" --hold -T \"held terminal\" -o mouse-bindings.quit=BTN_SIDE "
        L"-o locked-title=yes -c pipes.lua -o "+quote_argument(overrides)+L" -D src -e "+probe+
        L" sixel "+quote_argument((root/"tests").generic_wstring()));
    View v{find("held terminal"),server.pid};
    ASSERT_EQ(WaitForSingleObject(held.process.get(),500),WAIT_TIMEOUT);
    for (int i=0;i<100 && !sixel(v);++i) Sleep(20);
    ASSERT_TRUE(sixel(v));
    for (int i=0;i<4;++i) {
        if (i==1) {
            ASSERT_EQ(Process(app+L" reload "+to_wstring(server.pid)).finish(10000),0u);
            ASSERT_EQ(find("held terminal"),v.w);
            ASSERT_TRUE(sixel(v));
        }
        auto path=i%2?"second":"first";
        std::ofstream(path,std::ios::trunc)<<"";
        if (i<2) v.key(i?VK_F9:VK_F7);
        else v.post(i==2?WM_XBUTTONDOWN:WM_XBUTTONDBLCLK,2<<16);
        snapshot(held,path,"tests|END");
    }
    v.post(WM_XBUTTONDOWN,1<<16);
    EXPECT_EQ(held.finish(10000),57u);
}

TEST_F(Spawn,snapshots) {
    Server server;
    std::ofstream("pipe-selection.lua")<<R"lua(local t=require("termen")
t.keymap.set("F6",function(s)
    assert(s:text("output")=="历史\nABCDE\n末尾\n")
    s:select(1,0,3,0)
    t.set("main.locked-title",true)
    t.set("main.title","pipe-selected-ready")
end)
return {})lua";
    const string visible="ABCDE\n末尾\nprompt\n1\n2\n3\n4\n5\n6\n7\n8\n9\nEND";
    const string expected[]={visible,"> cmd\n历史\n"+visible,"历史\nABCDE\n末尾\n","BCD"};
    const wstring actions[]={L"visible",L"scrollback",L"command-output",L"selected"};
    wstring flags=L" --hold -c pipe-selection.lua -W 47x13 -D src";
    for (int i=0;i<4;++i)
        flags+=L" -o "+quote_argument(L"key-bindings.pipe-"+actions[i]+L"=["+probe+L" sink "+
               quote_argument((root/"snapshot").wstring())+L" exact] F"+to_wstring(7+i));
    flags+=L" -o key-bindings.search-start=F4 -o search-bindings.find-prev=F3 "
           L"-o search-bindings.find-next=F2 -- "+probe+L" pipe";
    for (auto target:{app,server.client()}) {
        Process p(target+flags);
        View v{find("pipe-source-ready"),target==app?p.pid:server.pid};
        for (int i=0;i<4;++i) {
            if (i==3) {
                v.key(VK_F6);
                ASSERT_EQ(find("pipe-selected-ready"),v.w);
            }
            std::ofstream("snapshot")<<"";
            v.key(VK_F7+i);
            snapshot(p,"snapshot","src|"+expected[i]);
        }
        ASSERT_TRUE(PostMessageW(v.w,WM_CLOSE,0,0));
        EXPECT_EQ(p.finish(10000),58u);
    }
}

TEST_F(Spawn,frame) {
    Server server;
    const string base=R"lua(local t=require("termen")
t.set("main.locked-title",true)
local function count(s,event)
    local n=(t.shared.get("test/windows") or {count=0}).count+1
    t.shared.set("test/windows",{count=n})
    t.set("main.title",event.type.."-"..n)
end
t.on("ready",count)
t.on("reload",count)
)lua";
    const string second_config=" return t.module.load('./style.lua')";
    std::ofstream("count.lua")<<base<<"return {}";
    std::ofstream("second.lua")<<base<<R"lua(t.keymap.set("F8",function()
        t.set("main.title","resumed-"..t.shared.get("test/windows").count) end))lua"<<second_config;
    std::ofstream("style.lua")<<"return {csd={preferred='none'}}";
    std::ofstream("third.lua")<<base<<"return t.module.load('./font.lua')";
    std::ofstream("font.lua")<<"return {}";
    const auto client=server.client(),command=app+L" reload "+to_wstring(server.pid);
    Process first(client+L" -o csd.hide-when-maximized=true -c count.lua -- cmd.exe /d /q");
    HWND framed=ready(server.pid,"ready-1");
    auto system_command=[&](UINT action) {
        require(owner(framed)==server.pid && SendMessageTimeoutW(framed,WM_SYSCOMMAND,action,0,
                                                                SMTO_ABORTIFHUNG,2000,nullptr));
    };
    system_command(SC_MAXIMIZE);
    EXPECT_TRUE(IsZoomed(framed));
    EXPECT_FALSE(GetWindowLongW(framed,GWL_STYLE)&WS_CAPTION);
    system_command(SC_RESTORE);
    EXPECT_FALSE(IsZoomed(framed));
    EXPECT_TRUE(GetWindowLongW(framed,GWL_STYLE)&WS_CAPTION);

    Process second(client+L" -c second.lua -o key-bindings.fullscreen=F11 -- cmd.exe /d /q");
    View plain{ready(server.pid,"ready-2"),server.pid};
    first.kill();
    first.finish();
    auto style=[&](LONG expected) {
        for (int i=0;i<100;++i) {
            if ((GetWindowLongW(plain.w,GWL_STYLE)&0xcc0000)==expected) return;
            Sleep(20);
        }
        FAIL()<<"frame style "<<GetWindowLongW(plain.w,GWL_STYLE);
    };
    style(WS_SYSMENU);
    plain.key(VK_F11);
    style(0);
    plain.key(VK_F11);
    style(WS_SYSMENU);

    // Observe evaluation before disconnecting. The coordinator checks every 200 ms.
    std::ofstream("second.lua")<<base<<R"lua(t.fs.write_file("validating","1")
        local deadline=t.timer.now()+750 while t.timer.now()<deadline do end)lua"<<second_config;
    Process abort(command);
    wait_file("validating");
    plain.key(VK_F8);
    ASSERT_TRUE(abort.live());
    abort.kill();
    abort.finish();
    ASSERT_EQ(ready(server.pid,"resumed-2"),plain.w);
    Process third(client+L" -c third.lua -- cmd.exe /d /q");
    auto peer=ready(server.pid,"ready-3");
    std::ofstream("second.lua")<<base<<second_config;
    std::ofstream("font.lua")<<"return { main = { font = 'Consolas:pixelsize=23:fontfeatures=ss01:fontfeatures=cv01=1' } }";
    std::ofstream("style.lua")<<"return { main = { unknown_key = true } }";
    EXPECT_EQ(Process(command).finish(),1u);
    style(WS_SYSMENU);
    std::ofstream("style.lua")<<"return {}";
    EXPECT_EQ(Process(command).finish(),0u);
    auto a=ready(server.pid,"reload-1"),b=ready(server.pid,"reload-2");
    ASSERT_TRUE((a==plain.w && b==peer) || (b==plain.w && a==peer));
    EXPECT_TRUE(GetWindowLongW(plain.w,GWL_STYLE)&WS_CAPTION);
    for (auto w:{a,b}) ASSERT_TRUE(PostMessageW(w,WM_CLOSE,0,0));
    EXPECT_EQ(second.finish(),130u);
    EXPECT_EQ(third.finish(),130u);
}
}
