// Expectations are independent of the parser, document generator and option table.
#include "../isolated_process.h"
#include "common/win_command.h"
#include <process.h>
#include <regex>

namespace {
fs::path exe,report;

wstring wide(const string& bytes) {
    if (bytes.empty()) return {};
    auto n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes.data(),int(bytes.size()),nullptr,0);
    require(n>0);
    wstring text(n,0);
    require(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes.data(),int(bytes.size()),text.data(),n)==n);
    return text;
}

string json(const string& text) {
    string result="\"";
    constexpr char digits[]="0123456789abcdef";
    for (unsigned char c:text) {
        if (c<32) {
            result+="\\u00";
            result+=digits[c>>4];
            result+=digits[c&15];
        } else {
            if (c=='"' || c=='\\') result+='\\';
            result+=c;
        }
    }
    return result+'"';
}

TEST_F(IsolatedProcess,cli) {
    auto app=termole::win::quote_argument(exe.native());
    require(SetEnvironmentVariableW(L"TERMEN_PROBE",exe.c_str()));
    require(SetEnvironmentVariableW(L"TERMEN_CMD_PROBE",app.c_str()));
    std::ofstream log(report,std::ios::binary);
    ASSERT_TRUE(log);
    log<<"[";
    bool first=true;
    auto run=[&](string name,std::initializer_list<string> args,DWORD status,
                 string outPattern="^$",string errPattern="^$",wstring command=L"") {
        SCOPED_TRACE(name);
        if (command.empty()) command=app;
        string tokens;
        for (auto& arg:args) {
            termole::win::append_argument(command,wide(arg));
            if (!tokens.empty()) tokens+=',';
            tokens+=json(arg);
        }
        auto [code,out,err]=run_command(std::move(command),8000);
        wide(out);
        wide(err);
        if (!first) log<<",\n";
        first=false;
        log<<"{\"name\":"<<json(name)<<",\"argv\":["<<tokens
            <<"],\"status\":"<<code<<",\"stdout\":"<<json(out)<<",\"stderr\":"<<json(err)<<",\"stderrHex\":\"";
        for (unsigned char c:err) {
            constexpr char digits[]="0123456789ABCDEF";
            log<<digits[c>>4]<<digits[c&15];
        }
        log<<"\"}";
        EXPECT_EQ(code,status);
        EXPECT_TRUE(std::regex_search(out,std::regex(outPattern)))<<outPattern<<" in "<<out;
        EXPECT_TRUE(std::regex_search(err,std::regex(errPattern)))<<errPattern<<" in "<<err;
        return err;
    };
    run("version",{"--version"},0,"^Termen \\d+\\.\\d+\\.\\d+\\r?\\nCopyright");
    run("licenses",{"--licenses"},0,"MIT License");
    run("help",{"--help"},0,"^Usage: termen ");
    run("checkHelp",{"--check-config","--help"},0,"Usage: termen --check-config");
    run("documentedCheck",{"-C","-d","info","-o","locked-title=true"},0,"^$","termen: configuration valid");
    run("check",{"-C","-t","xterm","-W","90x24","-d","info"},0,"^$","termen: configuration valid");
    run("aliases",{"--check-config","--class=Test","--term=xterm","--window-size-pixels=960x640","-dinfo"},0,"^$","termen: configuration valid");
    run("precedence",{"-C","-dinfo","-dnone","-o","locked-title=false","--override=locked-title=true"},0);
    std::ofstream("profile.lua")<<"return {profiles={work={title='retired'}}}";
    std::ofstream("old-pipe.lua")<<"return {pipe={visible={command='echo old',key='Ctrl+Shift+J'}}}";
    std::ofstream("old-window.lua")<<"return {window={width=700,height=420}}";
    run("oldWindow",{"-C","-c","old-window.lua"},230,"^$","window");
    run("oldPipe",{"-C","-c","old-pipe.lua"},230,"^$","pipe");
    run("retiredProfile",{"-C","--profile","work","-c","profile.lua"},2,"^$","profile");
    run("retiredTable",{"-C","-c","profile.lua"},230,"^$","profiles");
    std::ofstream("blocked.lua")<<"require('termen').process.run({'cmd.exe','/d','/c','echo child > child.txt'},nil,function() end) return {}";
    run("checkProcess",{"-C","-c","blocked.lua"},230,"^$","active callback");
    EXPECT_FALSE(fs::exists("child.txt"));
    run("missingConfig",{"-C","-c","missing.lua"},230,"^$",".+");
    run("badOverride",{"-C","-o","bad"},230,"^$","invalid override");
    run("badSize",{"-C","--window-size-chars=bad"},2,"^$","window-size-chars");
    run("sizeConflict",{"-C","-W","90x24","-w","960x640"},2,"^$","size");
    run("missingDirectory",{"-D"},2,"^$","missing argument for '-D'");
    run("directoryTwice",{"-C","--cwd",".","-D","."},2,"^$","directory");
    run("missingScript",{"--lua"},2,"^$","Try 'termen --lua --help'");
    run("missingProgram",{"--"},2,"^$","missing program");
    run("conflict",{"--pipe","--hold"},2,"^$","conflicts");
    run("empty",{"-C","--term",""},2,"^$","term");
    run("value",{"-T","--help","--bad"},2,"^$","--bad");
    const string unknown="unrecognized option ";
    run("unicodeName",{"--未知"},2,"^$",unknown+"'--未知'");
    run("unicodeValue",{"--log-level=测试"},2,"^$","invalid --log-level [^\\r\\n]*'测试'");
    const string expected="termen: "+unknown+"'--A未知😀Z'\r\nTry 'termen --help' for more information.\r\n";
    EXPECT_EQ(run("mixed",{"--A未知😀Z"},2,"^$",".+"),expected);
    run("cmdFile",{"/d","/c","%TERMEN_CMD_PROBE% --A未知😀Z 2>error.txt"},2,"^$","^$",L"cmd.exe");
    std::ifstream file("error.txt",std::ios::binary);
    EXPECT_EQ(string(std::istreambuf_iterator<char>(file),{}),expected);
    for (string shell:{"powershell.exe","pwsh.exe"})
        EXPECT_EQ(run(shell,{"-NoProfile","-NonInteractive","-Command","& $env:TERMEN_PROBE --A未知😀Z; exit $LASTEXITCODE"},
                      2,"^$",".+",wstring(shell.begin(),shell.end())),expected);
    run("invalidLevel",{"--log-level","bad","--help"},2,"^$","log-level");
    run("clientOrder",{"--client","1","--log-level","bad","--help"},2,"^$","invalid --log-level.*'bad'");
    run("clientHelp",{"--client","1","-N","--help"},0,"--no-wait");
    run("clientValue",{"--client","1","-T","--help"},2,"^$","missing program");
    run("badClient",{"--client","bad"},2,"^$","invalid PID");
    for (string flag:{"-S","--log-no-syslog"})
        run("removed-"+flag,{"--server",flag,"--help"},2,"^$",unknown+"'"+flag+"'");
    for (string flag:{"--cwd","-D","--working-directory"})
        run("badDir-"+flag,{flag,"missing-dir","--","cmd.exe","/d","/c","exit 0"},2,"^$","directory");
    run("serverHelp",{"-s","-p","ready.pid","--help"},0,"--print-pid");
    run("missingPid",{"cli","list","--server"},2,"^$","missing PID");
    run("queryConflict",{"cli","info","--current","--id","x"},2,"^$","conflicts");
    run("reload",{"reload","bad"},2,"^$","invalid PID");
    run("placement",{"--gui","--center","--x","0"},2,"^$","conflicts");
    run("opacity",{"--gui","--opacity","101"},2,"^$","10 to 100");
    run("clientLuaHelp",{"--client","4294967295","--lua","--help"},0,"^Usage: termen .*--lua FILE");
    run("clientGrid",{"--client","4294967295","-W","错","--","cmd.exe"},2,"^$","invalid size[\\s\\S]*'错'[\\s\\S]*Try 'termen --client --help'");
    run("clientMissing",{"--client","4294967295","--","cmd.exe"},1,"^$","^termen: [^\\r\\n]+\\r?\\n$");
    for (string value:{"0","1001","-1","4294967297","错",""})
        run("columns-"+value,{"--gui","--columns",value},2,"^$","--columns.*1 to 1000.*'"+value+"'");
    for (string flag:{"--c-gui","--smoke","--font_size=12","--program=cmd.exe"})
        run("removed-"+flag,{flag},2,"^$",unknown+"'"+flag+"'");
    run("configHelp",{"-C","-c","missing.lua","--help"},0,"Usage: termen --check-config");
    EXPECT_FALSE(fs::exists("ready.pid"));
    std::ofstream(L"参数.lua")<<"local t=require('termen') t.stdout.write(t.json.encode(t.app.args())) t.app.exit(37)";
    run("script",{"--pipe","--lua","参数.lua","--","--help","","a b"},37,"^\\[\"--help\",\"\",\"a b\"\\]$");
    std::ofstream("--help")<<"require('termen').app.exit(39)";
    run("literalHelp",{"--pipe","--lua","./--help"},39);
    run("child",{"--pipe","--","cmd.exe","/d","/c","echo","--help"},0,"^--help\\r?\\n$");
    run("status",{"--pipe","-e","cmd.exe","/d","/c","exit 2"},2);
    log<<"]\n";
    log.close();
    EXPECT_TRUE(log);
}
}

int wmain(int argc,wchar_t** argv) {
    if (argc!=3) return 2;
    auto runner=fs::absolute(argv[0]).parent_path()/L"termen_check.exe";
    if (_wspawnl(_P_WAIT,runner.c_str(),L"termen_check",L"--verify",nullptr)!=0) return 125;
    exe=fs::canonical(argv[1]);
    report=fs::absolute(argv[2]);
    testing::InitGoogleTest(&argc,argv);
    return run_checked_tests();
}
