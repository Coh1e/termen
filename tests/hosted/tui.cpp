#include "process.h"
#include <tlhelp32.h>

namespace {
HWND main_view(DWORD pid) {
    for (int i=0;i<125;++i) {
        HWND w=nullptr;
        while ((w=FindWindowExW(nullptr,w,L"TermenCGui",pid ? nullptr : L"TUI-test"))) {
            DWORD owner=0;
            GetWindowThreadProcessId(w,&owner);
            if ((pid && owner!=pid) || !IsWindowVisible(w) || GetWindow(w,GW_OWNER)) continue;
            if (auto view=FindWindowExW(w,nullptr,L"TermenViewWindow",nullptr)) return view;
        }
        Sleep(80);
    }
    throw std::runtime_error("no TUI view");
}
void no_child(const Process& parent) {
    FILETIME start,created,exit,kernel,user;
    ASSERT_TRUE(GetProcessTimes(parent.process.get(),&start,&exit,&kernel,&user));
    unique_handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0));
    PROCESSENTRY32W entry{sizeof(entry)};
    ASSERT_TRUE(Process32FirstW(snapshot.get(),&entry));
    do {
        if (entry.th32ParentProcessID!=parent.pid) continue;
        // A surviving process may report the PID of an earlier, unrelated parent.
        unique_handle child(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,entry.th32ProcessID));
        ASSERT_TRUE(child && GetProcessTimes(child.get(),&created,&exit,&kernel,&user))<<entry.szExeFile;
        EXPECT_LT(CompareFileTime(&created,&start),0)<<entry.szExeFile;
    } while (Process32NextW(snapshot.get(),&entry));
}
}

TEST_F(Hosted,tui) {
    fs::copy_file(previous/"termen.exe","termen.exe");
    auto examples=fs::path(SCRIPT).parent_path()/"../examples/tui";
    for (auto script:{"hello.js","confirm.js","select.js"}) fs::copy_file(examples/script,script);
    const wstring exe=L".\\termen.exe ";
    auto run=[&](wstring cmd,std::initializer_list<int> keys,DWORD code,string expected) {
        SCOPED_TRACE(testing::PrintToString(cmd));
        Process p(cmd,Streams::interactive,cmd.starts_with(exe)?0:CREATE_NO_WINDOW);
        std::cerr<<"TUI PID "<<p.pid<<" "<<testing::PrintToString(cmd)<<'\n';
        bool stream=cmd.ends_with(L"-- input");
        if (stream) {
            DWORD n;
            ASSERT_TRUE(WriteFile(p.in.get(),expected.data(),16384,&n,nullptr) && n==16384);
            Sleep(100);
            p.send(expected.substr(16384));
        } else if (cmd.ends_with(L"select.js")) p.send("one\n中文\r\n");
        else p.in.reset();
        if (keys.size()) {
            HWND view=main_view(cmd.starts_with(exe)?p.pid:0);
            HWND w=GetParent(view);
            ASSERT_TRUE(w);
            ASSERT_TRUE(p.live());
            if (cmd.ends_with(L"hello.js")) {
                // Window visibility precedes focus and the input loop.
                auto line=read_pipe(p.err,3000,'\n');
                ASSERT_NE(line.find("terminal started"),string::npos)<<line;
                no_child(p);
                ASSERT_TRUE(MoveWindow(w,150,150,660,320,TRUE));
                RECT bounds;
                ASSERT_TRUE(GetWindowRect(w,&bounds));
                EXPECT_EQ(bounds.right-bounds.left,660);
                EXPECT_EQ(bounds.bottom-bounds.top,320);
            } else EXPECT_EQ(GetWindowLongW(w,GWL_STYLE)&0xc40000,0);
            for (int key:keys) {
                if (key==WM_CLOSE) require(PostMessageW(w,WM_CLOSE,0,0));
                else if (key==WM_LBUTTONDOWN || key==WM_LBUTTONUP)
                    require(PostMessageW(w,key,0,MAKELPARAM(30,30)));
                // A nested loop may dispatch directly without the frame's key forwarding.
                else require(PostMessageW(view,WM_KEYDOWN,key,1));
            }
        }
        auto [status,out,err]=p.collect(10000);
        EXPECT_EQ(status,code);
        std::erase(out,'\r');
        if (out.ends_with('\n')) out.pop_back();
        EXPECT_TRUE(out==expected)<<out.substr(0,80);
        EXPECT_EQ(err,stream?"diagnostic":"");
    };
    auto confirm=exe+L"--pipe --borderless -T TUI-test -W 40x6 --js confirm.js";
    run(exe+L"-dinfo -lnever --js hello.js",{VK_ESCAPE},0,"");
    run(confirm,{VK_RETURN},1,"no");
    run(confirm,{VK_ESCAPE},130,"");
    std::ofstream("io.js")<<R"js(if (args[0] !== "input" || !env.XDG_CONFIG_HOME || typeof termen !== "undefined") exit(2);
let result = "";
stdin.onData(s => result += s);
stdin.onEnd(() => {
    const id = setInterval(() => exit(8), 1000);
    clearInterval(id);
    setTimeout(() => {
        tty.write("display only");
        stderr.write("diagnostic");
        stdout.write(result);
        exit(37);
    }, 5);
});)js";
    run(exe+L"--pipe --stderr --js io.js -- input",{},37,string(16383,'a')+"中文"+string(40000,'b'));
    run(exe+L"--pipe --borderless --js select.js",{VK_DOWN,VK_RETURN},0,"中文");
    std::ofstream("mouse.js")<<R"js(let down = false;
tty.onMouse(m => {
    if (m.type === "down") down = m.x >= 0 && m.y >= 0;
    if (m.type === "up") exit(down ? 0 : 1);
});)js";
    run(exe+L"--borderless --js mouse.js",{WM_LBUTTONDOWN,WM_LBUTTONUP},0,"");
    run(exe+L"--borderless -e cmd.exe /d /k",{WM_CLOSE},130,"");

    Process server(exe+L"--server --print-pid ready.pid");
    wait_file("ready.pid");
    std::ofstream("hosted.js")<<"globalThis.value=args[0]; setTimeout(()=>{stdout.write(value);exit(0)},400)";
    auto cmd=exe+L"--client "+to_wstring(server.pid)+L" --pipe --js hosted.js -- ";
    Process first(cmd+L"first"),second(cmd+L"second");
    first.in.reset();
    second.in.reset();
    auto a=first.collect(8000),b=second.collect(8000);
    EXPECT_EQ(a.status,0u);
    EXPECT_EQ(b.status,0u);
    EXPECT_EQ(a.out,"first");
    EXPECT_EQ(b.out,"second");
    std::ofstream("check.cmd")<<"@echo off\ntermen.exe --pipe --borderless -T TUI-test -W 40x6 --js confirm.js\necho STATUS=%errorlevel%\n";
    run(L"cmd.exe /d /c check.cmd",{VK_TAB,VK_RETURN},0,"yes\nSTATUS=0");
    std::ofstream("check.ps1")<<R"($r = & .\termen.exe --pipe --borderless -T TUI-test -W 40x6 --js confirm.js; "RESULT=$r STATUS=$LASTEXITCODE")";
    run(L"powershell.exe -NoProfile -File check.ps1",{VK_RETURN},0,"RESULT=no STATUS=1");
}
