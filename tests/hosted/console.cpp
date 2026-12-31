// Console endpoints for the spawn tests. Match replies byte for byte, including NUL.
#include <windows.h>
#include <array>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <io.h>
#include <fcntl.h>

using namespace std::string_literals;
using std::string, std::string_view, std::to_string;
namespace fs=std::filesystem;

static void exchange_bytes(string_view request,string_view reply) {
    std::cout<<request<<std::flush;
    for (unsigned char c:reply) if (std::cin.get()!=c) std::exit(91);
}

static string until(char end,size_t limit) {
    string result;
    while (result.size()<limit) {
        int c=std::cin.get();
        if (c==end) return result;
        if (c==EOF) break;
        result+=char(c);
    }
    std::exit(97);
}

static auto report(string_view prefix,int count) {
    exchange_bytes("",prefix);
    auto text=until('t',64);
    std::array<int,4> values{};
    const char* ptr=text.data();
    const char* end=ptr+text.size();
    for (int i=0;i<count;++i) {
        auto [next,ec]=std::from_chars(ptr,end,values[i]);
        if (ec!=std::errc{} || values[i]<1 || values[i]>65535) std::exit(99);
        if (i+1==count) {
            if (next!=end) std::exit(100);
        } else {
            if (next==end || *next!=';') std::exit(101);
            ptr=next+1;
        }
    }
    return values;
}

static int resize_probe() {
    exchange_bytes("\033]2;visibility-ready\a","v");
    const std::pair<string_view,string_view> probes[]={
        { "\033[?998n\033[?2033h", "\033[?999;1n\033[?999;1n" },
        { "\033]2;visibility-minimize\a", "\033[?999;2n" },
        { "\033[11t", "\033[2t" },
        { "\033]2;visibility-restore\a", "\033[?999;1n" },
        { "\033[11t\033[13;2t", "\033[1t\033[3;0;0t" },
        { "\033[?996n\033[?2031h", "\033[?997;2n" },
        { "\033[1;1H👩‍💻A\033]133;D;0\a", "old1:0A" },
        { "\033]2;theme-reload-ready\a", "v" },
        { "\033[2;1H👩‍💻B\033]133;D\a", "old2:nullAB" },
        { "\033[?996n", "\033[?997;2n" },
        { "\033]2;theme-retry-ready\a", "\033[?997;1n" },
        { "\033[3;1H👩‍💻C\033[4;1H\033]66;w=0;👩‍💻\aD\033]133;D;42\a", "new1:42ABCD" },
        { "\033]2;theme-toggle-ready\a", "\033[?997;2n" },
        { "\033]4;255;#224466\a\033]4;255;?\a", "\033]4;255;rgb:2222/4444/6666\a" },
        { "\033]10;#aabbcc\a\033]10;?\a", "\033]10;rgb:aaaa/bbbb/cccc\a" },
        { "\033]11;#112233\a\033]11;?\a", "\033]11;rgb:1111/2222/3333\a" },
        { "\033]11;[50]#804020\a\033]11;?\a", "\033]11;rgb:8080/4040/2020\a" },
        { "\033]11;rgba:24/68/ac/8000\a\033]11;?\a", "\033]11;rgb:2424/6868/acac\a" },
        { "\033]12;#ddeeff\a\033]12;?\a", "\033]12;rgb:dddd/eeee/ffff\a" },
        { "\033]17;#114477\a\033]17;?\a", "\033]17;rgb:1111/4444/7777\a" },
        { "\033]19;#aaccee\a\033]19;?\a", "\033]19;rgb:aaaa/cccc/eeee\a" },
    };
    for (auto [request,reply]:probes) exchange_bytes(request,reply);
    std::cout<<"\033[?2048h";
    auto first=report("\033[48;",4);
    if (first[0]!=13 || first[1]!=47 || first[2]%13 || first[3]%47) return 102;
    int h=first[2]/13,w=first[3]/47;
    std::cout<<"\033[14;2t\033[15t\033[19t";
    auto client=report("\033[4;",2),monitor=report("\033[5;",2),cells=report("\033[9;",2);
    if (client[0]<=first[2] || client[1]<=first[3]) return 122;
    if (cells[0]!=monitor[0]/h || cells[1]!=monitor[1]/w) return 123;
    std::cout<<"\033]2;size-probe-ready\a";
    auto second=report("\033[48;",4);
    if (second[0]==13 && second[1]==47) return 105;
    if (second[2]!=second[0]*h || second[3]!=second[1]*w) return 106;
    // The VT publishes its resize before the ConPTY resize request.
    // Confirm the same grid on a new round trip before reading the console.
    std::cout<<"\033[18t";
    auto confirmed=report("\033[8;",2);
    if (confirmed[0]!=second[0] || confirmed[1]!=second[1]) return 108;
    CONSOLE_SCREEN_BUFFER_INFO info{};
    if (!GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE),&info)) return 107;
    if (info.dwSize.X!=second[1] || info.dwSize.Y!=second[0]) return 109;
    return 42;
}

static int keypad_probe() {
    string query="\033]99;i=test:p=?;\033\\";
    string capability="\033]99;i=test:p=?;p=title,body,?,close,alive,icon,buttons:a=focus,report:c=1:o=unfocused,invisible:u=0,1,2:w=1:s=system,silent,error,warn,warning,info,question\033\\";
    exchange_bytes("\033]2;query-capability\a"+query,capability);
    string alive;
    for (int i=0;i<32;++i) alive+="\033]99;i=q"+to_string(i)+":p=alive;\033\\";
    exchange_bytes("\033]2;query-alive\a"+alive,alive);
    for (int i=0;i<16;++i)
        exchange_bytes("\033]99;i=missing:p=close;\033\\\033]99;i=probe:p=alive;\033\\"+query,
                       "\033]99;i=probe:p=alive;\033\\"+capability);
    exchange_bytes("\033[?1049h\033[?1007h\033[?1l\033]2;wheel-probe-ready\a","a\033[Ab\033[Bc");
    exchange_bytes("\033[?1007l\033P+q5846\033\\","\033P1+r5846\033\\");
    exchange_bytes("\033]2;wheel-disabled\a","de");
    exchange_bytes("\033[?1007h\033[?1h\033P+q5846\033\\","\033P1+r5846\033\\");
    exchange_bytes("\033]2;wheel-application\a","\033OAd\033OBe");
    exchange_bytes("\033[?1l\033[?1049l\033[?1000h\033[?1006h\033[?1035l\033=\033]2;keypad-probe-ready\a",
        "gh\033[<64;1;1Miabcdefghi\033Oq中文\0\033[A中文\0\033[A\033[1;2P\033[1;2R\033[24;2~"
        "\033[<128;1;1M\033[<128;1;1m\033[<129;1;1M\033[<129;1;1m"
        "\033[<0;1;1M\033[<2;1;1M\033[<0;1;1m\033[<2;1;1m!\033x"s);
    std::cout<<"\033[>11u\033]2;kitty-probe-ready\a"<<std::flush;
    auto actual=until('!',192);
    for (string mod:{"1","65","129","193"}) {
        auto key=[&](string code,string kind) {
            return "\033["+code+(kind.empty() && mod=="1"?"":";"+mod+kind)+"u";
        };
        auto sequence=[&](string code){return key(code,"")+key(code,":2")+key(code,":3");};
        if (actual==key("57447",":3")+key("57442",":3")+sequence("32")+
                    key("57363",":3")+key("57435",":3")+sequence("57387")) return 43;
    }
    return 102;
}

int wmain(int argc,wchar_t** argv) {
    if (argc<2) return 1;
    std::wstring_view role=argv[1];
    _setmode(_fileno(stdin),_O_BINARY);
    _setmode(_fileno(stdout),_O_BINARY);
    if (role==L"sink" && argc>=3) {
        string data(std::istreambuf_iterator<char>(std::cin),{});
        if (argc==3) {
            data.erase(0,data.find_first_not_of("\r\n"));
            data.erase(data.find_last_not_of("\r\n")+1);
        }
        std::ofstream output(argv[2],std::ios::binary);
        output<<fs::current_path().filename().string()<<"|"<<data;
        return output?23:1;
    }
    if (!SetConsoleOutputCP(CP_UTF8) || !SetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE),
        ENABLE_PROCESSED_OUTPUT|ENABLE_VIRTUAL_TERMINAL_PROCESSING)) return 90;
    if (role==L"pipe") {
        std::cout<<"\033]133;A\a> \033]133;B\acmd\r\n\033]133;C\a历史\r\n\033]133;P;k=r\aABCDE\r\n末尾\r\n"
                   "\033]133;D;0\a\033]133;D\a\033]133;A\aprompt\r\n1\r\n2\r\n3\r\n4\r\n5\r\n6\r\n7\r\n8\r\n9\r\nEND\033]2;pipe-source-ready\a";
        return 58;
    }
    if (argc==3 && std::wstring_view(argv[2])!=L"-") {
        auto dir=fs::path(argv[2]).generic_u8string();
        std::cout<<"\033]7;file:///"<<reinterpret_cast<const char*>(dir.c_str())<<"\a";
    }
    if (role==L"sixel") {
        std::cout<<"\033[?25l\033[?5h\033P7;1q#1;2;100;0;0!100~$#2;2;0;0;100!50~\033\\\r\nEND";
        return 57;
    }
    if (role==L"spawn") {
        std::cout<<"\033]2;spawn-"<<(argc==3?"source-ready":fs::current_path().filename().string())<<"\a"<<std::flush;
        Sleep(30000);
        return 0;
    }
    if (!SetConsoleMode(GetStdHandle(STD_INPUT_HANDLE),ENABLE_VIRTUAL_TERMINAL_INPUT)) return 91;
    if (role==L"keypad" && SetConsoleCP(CP_UTF8)) return keypad_probe();
    if (role==L"resize") return resize_probe();
    return 2;
}
