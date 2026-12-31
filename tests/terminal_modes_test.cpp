#include "core/terminal.h"
#include <iostream>
#include <cstdio>
#include <string>

static int control_sequences()
{
    static const struct { std::string_view input,output; int x,y; } cases[]={
        {"AB\bC","AC",2,0},
        {"12345678A\b\bX","1234567XA",7,0},
        {"\033[3g\033[5G\033H\r\tT","    T",5,0},
        {"a\nb\013c\014d","a\n b\n  c\n   d",4,3},
        {"A\r\nB\r\nC\r\nD\033[2;3r\033[3;2H\nX","A\nC\n X\nD",2,2},
        {"A\r\nB\r\nC\r\nD\033[2;3r\033[3;2H\033DX","A\nC\n X\nD",2,2},
        {"A\r\nB\r\nC\r\nD\033[2;3r\033[3;2H\033EX","A\nC\nX\nD",1,2},
        {"A\r\nB\r\nC\r\nD\033[2;3r\033[2;2H\033MX","A\n X\nB\nD",2,1},
        {"\033(0q\033(Bq\033)0\016q\017q","─q─q",4,0},
        {"\033*0\033Nqq\033+0\033Oxx","─q│x",4,0},
        {"\033[2;3r\033[?6h\033[99B\033[99CX\033[99A\033[99DY","\nY\n       X",1,1},
        {"\033[2;3r\033[?6h\033[2dX\033[?6lY","Y\n\nX",1,0},
        {"\033[?7l123456789\033[?7hXY","1234567XY",1,1},
        {"12345678\033[?7;25hX","1234567X",7,0},
        {"12345678\033[?7sX","12345678X",1,1},
        {"\033[?7s12345678\033[?7rX","1234567X",7,0},
        {"\033[?7l12345678XY","1234567Y",7,0},
        {"\033)0\016qq\033cq","q",1,0},
        {"\033[B\033[CX\033[A\033[DY"," Y\n X",2,0},
        {"\033[2d\033[3GX\033[e\033[2aY\033[2EJ\033[99FK","K\n  X\n     Y\nJ",1,0},
        {"\033[99d\033[99`X\033[GZ","\n\n\nZ      X",1,3},
        {"A\r\nB\r\nC\r\nD\033[2;3r\033[S","A\nC\n\nD",0,0},
        {"A\r\nB\r\nC\r\nD\033[2;3r\033[T","A\n\nB\nD",0,0},
        {"abcdef\033[3G\033[s\033[4;7H\033[uZ","abZdef",3,0},
        {"abcdef\033[3G\033[K","ab",2,0},
        {"abcdef\033[3G\033[1K","   def",2,0},
        {"abcdef\033[3G\033[2K","",2,0},
        {"A\r\nB\r\nC\r\nD\033[2;3r\033[2;1H\033[J","A",0,1},
        {"A\r\nB\r\nC\r\nD\033[2;3r\033[2;1H\033[1J","\n\nC\nD",0,1},
        {"A\r\nB\r\nC\r\nD\033[2;3r\033[2J","",0,0},
        {"A\r\nB\r\nC\r\nD\033[2;3r\033[2;2H\033[L","A\n\nB\nD",0,1},
        {"A\r\nB\r\nC\r\nD\033[2;3r\033[2;2H\033[M","A\nC\n\nD",0,1},
        {"abcdef\033[3G\033[2P","abef",2,0},
        {"abcdef\033[3G\033[2@","ab  cdef",2,0},
        {"abcdef\033[3G\033[2X","ab  ef",2,0},
        {"a中b\033[2G\033[2P","ab",1,0},
        {"a中b\033[2G\033[@","a 中b",1,0},
        {"a中b\033[2G\033[2X","a  b",1,0},
        {"a\033[2b中\033[b","aaa中中",7,0},
    };
    int failures=0;
    for (const auto& test : cases) for (bool split : {false,true}) {
        termole_vt *vt=nullptr;
        if (termole_vt_create(8,4,&vt)) return 1;
        if (split) {
            for (char byte : test.input)
                if (termole_vt_feed(vt,&byte,1)) ++failures;
        } else if (termole_vt_feed(vt,test.input.data(),test.input.size())) ++failures;
        char text[256]={};
        const termole_frame *frame=nullptr;
        if (termole_vt_text(vt,text,sizeof text,nullptr) || termole_vt_frame(vt,&frame) ||
            test.output!=text || frame->cursor_column!=test.x || frame->cursor_row!=test.y) {
            std::cerr<<"control case "<<(&test-cases)<<" split="<<split<<" got ("
                     <<(frame ? frame->cursor_column : -1)<<","<<(frame ? frame->cursor_row : -1)
                     <<") ["<<text<<"] expected ("<<test.x<<","<<test.y<<") ["<<test.output<<"]\n";
            ++failures;
        }
        termole_vt_free(vt);
    }
    return failures;
}

#include "capability_replies.h"

static int capabilities()
{
    int failures = 0;
    termole::Terminal t(40, 5);
    std::string replies;
    t.set_response_handler([&](std::string_view s) { replies += s; });
    auto feed = [&](std::string_view s) {
        for (unsigned char c : s) t.input(c);
    };
    auto check = [&](bool ok, const char *name) {
        if (!ok) { ++failures; std::cerr << name << " failed\n"; }
    };
    auto reply = [&](std::string_view expected) {
        check(replies == expected, "ordered mode replies");
        replies.clear();
    };
    check(t.set_terminfo_name("xterm"),"session terminfo");
    static_assert(sizeof capability_replies / sizeof *capability_replies == 276);
    auto probe = [&](std::string_view name, const char *value) {
        constexpr char digits[] = "0123456789abcdef";
        std::string key;
        for (unsigned char c : name) {
            key += digits[c >> 4];
            key += digits[c & 15];
        }
        feed("\033P+q" + key + "\033\\");
        std::string expected = (value ? "\033P1+r" : "\033P0+r") + key;
        if (value && *value) expected += std::string("=") + value;
        check(replies == expected + "\033\\", std::string(name).c_str());
        replies.clear();
    };
    for (auto cap : capability_replies) {
#if defined(__linux__)
        if (std::string_view(cap.name) == "query-os-name") cap.hex = "4C696E7578";
#elif defined(__APPLE__)
        if (std::string_view(cap.name) == "query-os-name") cap.hex = "44617277696E";
#endif
        probe(cap.name, cap.hex);
    }
    for (auto name : {"kf0","kf01","kf64","kf1x","kDN2","kDN8","kLFT33"})
        probe(name, nullptr);
    probe(std::string_view("am\0", 3), nullptr);
    feed("\033P+q544e\030\033P+qXYZ;1;zz\033\\");
    reply("");
    feed("\033P+q54");
    reply("");
    t.configure_sixel(false);
    feed("4E\033\\");
    t.configure_sixel(true);
    reply("\033P1+r544E=787465726D\033\\");
    feed("\033P+q544e;6162637879;436f;524742;6b63757531\033\\");
    reply("\033P1+r544e=787465726D\033\\\033P0+r6162637879\033\\\033P1+r436f=323536\033\\"
          "\033P1+r524742=38\033\\\033P1+r6b63757531=1B4F41\033\\");
    feed("\033c\033P+q544e;6e616d65\033\\");
    reply("\033P1+r544e=787465726D\033\\\033P1+r6e616d65=787465726D\033\\");
    feed("\033P+q5846;616d;6277;7061697273;ff;7061697273;636c656172;71756572792D6F732D6E616D65\033\\");
    reply("\033P1+r5846\033\\\033P1+r616d\033\\\033P1+r6277\033\\\033P1+r7061697273=3635353336\033\\"
          "\033P0+rff\033\\\033P1+r7061697273=3635353336\033\\\033P1+r636c656172=1B5B481B5B324A\033\\"
#if defined(_WIN32)
          "\033P1+r71756572792D6F732D6E616D65=57696E646F7773\033\\"
#elif defined(__APPLE__)
          "\033P1+r71756572792D6F732D6E616D65=44617277696E\033\\"
#elif defined(__linux__)
          "\033P1+r71756572792D6F732D6E616D65=4C696E7578\033\\"
#else
          "\033P0+r71756572792D6F732D6E616D65\033\\"
#endif
    );
    termole::Terminal other(20,8);
    other.set_response_handler([&](std::string_view s){ replies+=s; });
    check(other.set_terminfo_name("other") && t.set_terminfo_name(std::string(128,'x')) &&
          !t.set_terminfo_name(std::string(129,'x')),"bounded session name");
    const std::string_view query="\033P+q6e616d65;637570;6372;696e64;4d73\033\\";
    const std::string tail="\033P1+r637570=1B5B256925703125643B257032256448\033\\"
        "\033P1+r6372=0D\033\\\033P1+r696e64=0A\033\\\033P1+r4d73=1B5D35323B25703125733B25703225731B5C\033\\";
    feed(query);
    std::string xs;
    for (int i=0;i<128;++i) xs+="78";
    reply("\033P1+r6e616d65="+xs+"\033\\"+tail);
    for (unsigned char c:query) other.input(c);
    reply("\033P1+r6e616d65=6F74686572\033\\"+tail);
    feed("\033P+q544e;"+std::string(4096,'a')+"\033\\");
    reply("");
    return failures;
}

static int clipboard_sequences()
{
    using Policy = termole::Terminal::ClipboardPolicy;
    termole::Terminal t(40,4);
    auto send = [&](std::string_view s) { for (unsigned char c : s) t.input(c); };
    const std::string copy = "\033]52;c;5Lit5paH\a", query = "\033]52;p;?\033\\";
#define EXPECT_CLIP(x) do { if (!(x)) { std::cerr << "OSC 52 line " << __LINE__ << '\n'; return 1; } } while (0)
    send(copy + query);
    EXPECT_CLIP(t.take_clipboard().empty());
    t.clipboard_policy(Policy::Copy);
    send(copy.substr(0,6));
    send(copy.substr(6) + query);
    auto q = t.take_clipboard();
    EXPECT_CLIP(q.size()==1 && q[0].text=="中文" && q[0].bell && !q[0].query);
    t.clipboard_policy(Policy::Paste);
    send(copy + query);
    q = t.take_clipboard();
    EXPECT_CLIP(q.size()==1 && q[0].query && q[0].target=='p' && !q[0].bell);
    send("\033]52;p;?");
    send("\a" + query + "\033]52;c;?\a");
    q = t.take_clipboard();
    EXPECT_CLIP(q.size()==3 && q[0].bell && !q[1].bell && q[2].bell);
    t.clipboard_policy(Policy::Enabled);
    for (auto reset : {"\033[!p","\033c"}) {
        send(copy + query + reset + "\033]52;p;Yg==\a");
        q = t.take_clipboard();
        EXPECT_CLIP(q.size()==1 && q[0].text=="b");
    }
    for (const auto &item : std::array<std::string,6>{"cp","pc","sspc","","s","xc"}) {
        auto prefix = "\033]52;" + item + ";";
        send(prefix + "YQ==\a" + prefix + "?\a");
        q = t.take_clipboard();
        EXPECT_CLIP(q.size()==2 && q[0].text=="a" && q[1].query);
        for (const auto &r : q) {
            EXPECT_CLIP(r.bell && r.target==(item.empty() || item=="xc" ? 'c' : item.front()));
            EXPECT_CLIP(r.alternate==(item=="cp" ? 'p' : item=="pc" || item=="sspc" ? 'c' : 0));
        }
    }
    for (auto raw : {"AA==","***","/w==","YQ=","4g==","YQ==\030","Y\nQ=="})
        send(std::string("\033]52;cp;") + raw + "\a");
    EXPECT_CLIP(t.take_clipboard().empty());
    for (auto target : {"c","s","pc",""}) for (auto payload : {"?","YQ=="}) {
        auto prefix = std::string("\033]52;") + target + ";";
        send(prefix + payload);
        t.clipboard_policy(Policy::Disabled);
        t.clipboard_policy(Policy::Enabled);
        send("\a");
        EXPECT_CLIP(t.take_clipboard().empty());
        t.clipboard_policy(Policy::Disabled);
        send(prefix);
        t.clipboard_policy(Policy::Enabled);
        send(std::string(payload) + "\033\\" + query);
        q = t.take_clipboard();
        EXPECT_CLIP(q.size()==1 && q[0].target=='p');
    }
    send("\033]52;cp;Y");
    t.clipboard_policy(Policy::Disabled);
    t.clipboard_policy(Policy::Copy);
    send("Q==\a\033]52;cp;?\a");
    EXPECT_CLIP(t.take_clipboard().empty());
    t.clipboard_policy(Policy::Paste);
    send("\033]52;cp;YQ==\a\033]52;cp;?\033\\");
    q = t.take_clipboard();
    EXPECT_CLIP(q.size()==1 && q[0].query && !q[0].bell);
    t.clipboard_policy(Policy::Enabled);
    send(copy + query);
    EXPECT_CLIP(t.take_clipboard().size()==2);
    send(copy + query);
    t.clipboard_policy(Policy::Disabled);
    EXPECT_CLIP(t.take_clipboard().empty());
    t.clipboard_policy(Policy::Enabled);
    for (int i=0;i<17;++i) send(query);
    EXPECT_CLIP(t.take_clipboard().size()==16);
    std::string large;
    for (int i=0;i<349525;++i) large += "YWFh";
    send("\033]52;c;" + large + "YQ\a" + copy + query);
    q = t.take_clipboard();
    EXPECT_CLIP(q.size()==2 && q[0].text.size()==1048576 && q[1].query);
#undef EXPECT_CLIP
    return 0;
}

int terminal_modes_test(int,char**)
{
    int failures = control_sequences()+capabilities()+clipboard_sequences();
    termole::Terminal t(40, 5);
    std::string replies;
    t.set_response_handler([&](std::string_view s) { replies += s; });
    auto feed = [&](std::string_view s) {
        for (unsigned char c : s) t.input(c);
    };
    auto check = [&](bool ok, const char *name) {
        if (!ok) { ++failures; std::cerr << name << " failed\n"; }
    };
    auto cursor = [&](int x, int y) {
        auto frame = t.snapshot();
        check(frame.cursor_column == x && frame.cursor_row == y, "insertion cell");
    };
    auto reply = [&](std::string_view expected) {
        check(replies == expected, "ordered mode replies");
        replies.clear();
    };
    feed("\033[?69$p\033[?69h\033[3;7s\033[?6h\033[?69$p\033[6n");
    reply("\033[?69;2$y\033[?69;1$y\033[1;1R");
    cursor(2,0);
    feed("\033[2;4H\033[6n\033[9;2s\033[6n");
    reply("\033[2;4R\033[2;4R");
    cursor(5,1);
    feed("\033[!p\033[?69$p\033[H");
    reply("\033[?69;2$y");
    cursor(0,0);
    feed("\033[?69h\033[3;7s\033[?6h\033[5;1H12345X");
    check(t.scrollback_line_count()==0,"partial scroll does not create history");
    cursor(3,4);
    t.resize(4,3);
    feed("\033[H1234X");
    cursor(1,1);
    t.resize(40,5);
    feed("\033c\033[?69$p");
    reply("\033[?69;2$y");
    feed("\033[?5$p\033[?5h\033[?5s\033[?5l\033[?5r\033[?5$p\033c\033[?5$p");
    reply("\033[?5;2$y\033[?5;1$y\033[?5;2$y");
    feed("\033[4h\033[4$p\033[?737769$p\033[?65535$p\033[4l\033[4$p\033[?2004h\033[?2004$p");
    reply("\033[4;1$y\033[?737769;1$y\033[?65535;0$y\033[4;2$y\033[?2004;1$y");
    feed("ab\r\033[4hX\033[4l");
    auto inserted = t.snapshot();
    check(inserted.cells[0].character == 'X' && inserted.cells[1].character == 'a' &&
          inserted.cells[2].character == 'b', "insert mode");
    feed("\033c\033[?1000h");
    for (auto change : {"", "\033[?1001h", "\033[?1001l", "\033[?1001s\033[?1001r"}) {
        feed(change);
        feed("\033[?1001$p\033[?1000$p");
        reply("\033[?1001;4$y\033[?1000;1$y");
    }
    for (auto enter : {"\033[?47h", "\033[?1047h", "\033[?1049h"}) {
        feed(enter);
        feed("\033[?47$p\033[?1047$p\033[?1049$p");
        reply("\033[?47;1$y\033[?1047;1$y\033[?1049;1$y");
        feed("\033[?1047l\033[?47$p\033[?1047$p\033[?1049$p");
        reply("\033[?47;2$y\033[?1047;2$y\033[?1049;2$y");
    }
    for (std::string id : {"47", "1047"}) {
        feed("\033c\033[2;3H\0337\033[3;6H\033[?" + id + "h");
        cursor(5, 2);
        feed("\033[4;9H\033[?" + id + "l");
        cursor(8, 3);
        feed("\0338");
        cursor(2, 1);
    }
    feed("\033c\033[2;7H\033[?2004h\033[?1048;2004s\033[3;8H\033[?2004l\033[?2004r\0338");
    cursor(6, 1);
    check(t.bracketed_paste(), "saved bracketed paste");
    feed("\033[3;9H\033[?2004;1048s\033[H\033[?1048l");
    cursor(8, 2);
    feed("\033[4;11H\033[?1048s\033[H\0338");
    cursor(10, 3);
    feed("\033[H\033[?1048;\030\033[?2004s\0338");
    cursor(10, 3);
    feed("\033[?1049h\033[2;5H\033[?1048s\033[H\0338");
    cursor(4, 1);
    feed("\033[?1049l");
    cursor(10, 3);
    feed("\033c\033[?47hkept\033[?47s\033[?47l\033[?1047r");
    check(t.alternate_screen(), "restore via 1047");
    feed("\033[Hsecond\033[?1049s\033[?47l\033[?47r\033[?1049$p");
    reply("\033[?1049;1$y");
    for (const auto &cell : t.snapshot().cells) check(cell.character == 0, "clean alternate grid");
    feed("\033[?47l\033[?47s\033[?1049h\033[?1049r");
    check(!t.alternate_screen(), "restore via 1049");
    feed("\033c\033[?1048s\033[2;5H\033[?1048r\033[H\0338");
    cursor(4, 1);
    feed("\033[?47h\033[?47s\033[?47l\033[3;7H\033[?1048;47r\033[?47l\033[H\0338");
    cursor(6, 2);
    feed("\033[1;10H\033[?47;1048r");
    check(t.alternate_screen(), "restore before saving cursor");
    auto alt = t.snapshot();
    feed("\033[2;2H\0338");
    cursor(alt.cursor_column, alt.cursor_row);
    feed("\033[?47l\033[H\0338");
    cursor(6, 2);
    feed("\033c\033[?1047h\033[?1047s\033[?1047l");
    check(!t.alternate_screen(), "leave 1047");
    feed("\033[?1049r");
    check(t.alternate_screen(), "restore alias");
    feed("\033[?1049;");
    for (int i = 0; i < 31; ++i) feed("1;");
    feed("2004l");
    check(t.alternate_screen(), "ignore oversized list");
    feed("\033[?1049l\033[?1049s\033[?1047h\033[?1047r");
    check(!t.alternate_screen(), "restore primary");
    int changes = 0;
    t.set_title_handler([&](std::wstring_view) { ++changes; });
    feed("\033c\033[22t\033]2;outer\a\033[22;2t\033]2;inner\a\033[23;1t");
    check(t.title() == L"inner", "ignore icon stack");
    changes = 0;
    feed("\033[23;0t");
    check(t.title() == L"outer" && changes == 1, "restore outer title");
    feed("\033[23;2t");
    check(t.title().empty(), "restore empty title");
    feed("\033]2;stale\a\033[22t\033c\033[23t");
    check(t.title().empty(), "RIS clears title stack");
    for (int i = 0; i < 128; ++i) feed("\033]2;" + std::to_string(i) + "\a\033[22;2t");
    feed("\033]2;overflow\a\033[22;0t");
    for (int i = 127; i >= 0; --i) {
        feed("\033[23;0t");
        check(t.title() == std::to_wstring(i), "title stack order");
    }
    feed("\033]2;keep\a\033[22;1t\033[22;3t\033]2;current\a");
    changes = 0;
    feed("\033[23;2t\033[23t");
    check(!changes && t.title() == L"current", "ignore invalid title targets and underflow");
    feed("\033]2;");
    t.input(U'项'); t.input(U'目');
    check(!changes, "incomplete OSC");
    t.input(U'一');
    feed("\033\\");
    check(changes == 1, "split title notification");
    auto owned = t.title();
    feed("\033]0;new\a");
    check(owned == L"项目一", "owned Unicode title");
    feed("\033]2;\a");
    check(t.title().empty(), "reset via OSC");
    feed("\033]2;active\a");
    changes = 0;
    feed("\033c");
    check(changes == 1 && t.title().empty(), "RIS title notification");
    using Method = termole::Terminal::WidthMethod;
    auto joined = [&]() { for (char32_t cp : std::u32string_view(U"👩‍💻")) t.input(cp); };
    for (auto method : {Method::DoubleWidth, Method::Max, Method::Wcswidth}) {
        t.width_method(method);
        t.reset();
        int width = method == Method::Wcswidth ? 4 : 2;
        joined();
        cursor(width, 0);
        feed("\033]2;");
        joined();
        feed("\a");
        t.input(0x2764);
        t.input(0xfe0f);
        cursor(width + (method == Method::DoubleWidth ? 2 : 1), 0);
        check(t.text().starts_with("👩‍💻❤️"), "width method preserves text");
        feed("\033c");
        joined();
        cursor(width, 0);
        feed("\033[?2027l\r");
        joined();
        cursor(4, 0);
        if (method != Method::DoubleWidth) {
            feed("\033[?2027h\033[?2027s\033[?2027$p\033[?2027l\033[?2027$p");
            reply("\033[?2027;4$y\033[?2027;4$y");
            t.width_method(Method::DoubleWidth);
            feed("\033[?2027$p\033[?2027r\033[?2027$p");
            reply("\033[?2027;2$y\033[?2027;1$y");
        }
    }
    t.grapheme_default(false);
    t.reset();
    joined(); t.input('!'); cursor(5, 0);
    feed("\033[?2027h\r\n");
    joined(); t.input('!'); cursor(3, 1);
    feed("\033c");
    joined(); t.input('!'); cursor(5, 0);
    t.resize(40, 10);
    feed("\033c\033[5n\033[4;9r\033[5;7H\033[6n\033[?6h\033[2;7H\033[6n\033[>c\033[=c");
    int major = 0, minor = 0, patch = 0;
    std::sscanf(TERMOLE_VERSION_STRING, "%d.%d.%d", &major, &minor, &patch);
    char expected[120];
    std::snprintf(expected, sizeof expected,
        "\033[0n\033[5;7R\033[2;7R\033[>1;%02d%02d%02d;0c\033P!|5445524d\033\\", major, minor, patch);
    reply(expected);
    feed("\033[?6l\033[10;40H\033[6\030\033[9n\033[6n\033[5n");
    reply("\033[10;40R\033[0n");
    feed("\033c\033=\033[?66$p\033[?1035$p\033[?1035l\033[?66;1035s\033>\033[?66$p");
    reply("\033[?66;1$y\033[?1035;1$y\033[?66;2$y");
    feed("\033[?1035h\033[?66;1035r");
    check(t.application_keypad() && !t.num_lock_override(), "restore keypad and NumLock modes");
    feed("\033c");
    check(!t.application_keypad() && t.num_lock_override(), "keypad defaults on RIS");
    for (std::string resource : {"0","00","1","2","0;0","65540;1","9999999999999;0"}) {
        feed("\033[>4;2m\033[>" + resource + "m\033[?4m");
        reply("\033[>4;2m");
        check(t.modify_other_keys() == 2, "independent modifyOtherKeys");
    }
    for (std::string reset : {"m","4m","4n","4;1m"}) {
        feed("\033[>4;2m\033[>" + reset);
        check(t.modify_other_keys() != 2, "modifyOtherKeys reset");
    }
    feed("a");
    check(!t.snapshot().cells[0].attributes, "keyboard resources do not set SGR");
    feed("\033[>4;2m\033c\033[?4m");
    reply("\033[>4;1m");
    feed("\033[?u\033[>11u\033[?u\033[<u\033[?u\033[?0m\033[?1m\033[?2m\033[?4m\033[>4;2m\033[?4m\033[>4n\033[?4m\033[>q");
    reply("\033[?0u\033[?11u\033[?0u\033[>0;0m\033[>1;1m\033[>2;1m\033[>4;1m\033[>4;2m\033[>4;1m\033P>|Termen(" TERMOLE_VERSION_STRING ")\033\\");
    feed("a\033[sbc\033[=1u\033[>3u\033[=12;2u\033[=2;3u\033[?u");
    reply("\033[?13u");
    cursor(3, 0);
    feed("\033[u");
    cursor(1, 0);
    feed("\033[?1049h\033[?u\033[>9u\033[?1049l\033[?u\033[>7u\033[<2u\033[?u");
    reply("\033[?0u\033[?13u\033[?1u");
    for (int i = 0; i < 20; ++i) feed("\033[>31u");
    feed("\033[<9999u");
    check(!t.kitty_flags(), "keyboard stack underflow");
    feed("\033[>7u\033c\033[?u\033[?1049h\033[?u\033c");
    reply("\033[?0u\033[?0u");
    termole::Terminal other(20, 3);
    check(t.meta_mode() == 0, "default Alt escape");
    feed("\033[?1036l\033[?1034;1036s");
    check(t.meta_mode() == 1, "Alt sets high bit");
    feed("\033[?1034;1036l\033[?1034$p\033[?1036$p");
    check(t.meta_mode() == 2, "plain Alt");
    reply("\033[?1034;2$y\033[?1036;2$y");
    feed("\033[?1036;1034r\033[?1034$p\033[?1036$p");
    reply("\033[?1034;1$y\033[?1036;2$y");
    check(t.meta_mode() == 1 && other.meta_mode() == 0, "session-local Alt restore");
    feed("\033[?1034l\033c\033[?1034$p\033[?1036$p");
    reply("\033[?1034;1$y\033[?1036;1$y");
    for (bool enabled : {false,true}) {
        feed("\033c");
        t.alternate_scroll_default(enabled);
        feed("\033[?1007$p");
        reply(enabled ? "\033[?1007;1$y" : "\033[?1007;2$y");
        feed(enabled ? "\033[?1007l" : "\033[?1007h");
        feed("\033[?1007$p");
        reply(enabled ? "\033[?1007;2$y" : "\033[?1007;1$y");
        feed("\033c\033[?1007$p");
        reply(enabled ? "\033[?1007;1$y" : "\033[?1007;2$y");
    }
    feed("\033[?1007h");
    check(!t.alternate_scroll(3),"primary scroll");
    feed("\033[?1049h\033[?1007h");
    check(t.alternate_scroll(2),"alternate down");
    reply("\033[B\033[B");
    feed("\033[?1h");
    check(t.alternate_scroll(-1),"application up");
    reply("\033OA");
    feed("\033[?1007l");
    check(t.alternate_scroll(1),"disabled consumes");
    feed("\033[?1049l");
    check(!t.alternate_scroll(1),"primary restored");
    reply("");
    feed("\033c\033[?99");
    feed("6n\033[?996;1n\033[?996\030n");
    t.set_light_theme(true);
    feed("\033[?2031h");
    reply("\033[?997;1n");
    t.set_light_theme(false);
    t.set_light_theme(false);
    t.set_light_theme(true);
    reply("\033[?997;1n\033[?997;2n");
    feed("\033[?2031s\033[?2031l");
    t.set_light_theme(false);
    feed("\033[?2031r");
    t.set_light_theme(true);
    reply("\033[?997;2n");
    feed("\033c\033[?996n");
    t.set_light_theme(false);
    reply("\033[?997;2n");
    feed("\033c");
    const std::string caps = "\033]99;i=0:p=?;p=title,body,?,close,alive,icon,buttons:a=focus,report:c=1:o=unfocused,invisible";
    const std::string sounds = ":u=0,1,2:w=1:s=system,silent,error,warn,warning,info,question";
    t.allow_focused_notifications(true);
    feed("\033c\033]99;p=?;\a");
    reply(caps + ",always" + sounds + "\a");
    t.allow_focused_notifications(false);
    feed("\033]99;p=?;\033\\");
    reply(caps + sounds + "\033\\");
    t.set_cursor_default(3);
    check(t.cursor_code()==3,"blinking underline default");
    feed("\033[?12l\033[?12$p\033P$q q\033\\");
    reply("\033[?12;2$y\033P1$r3 q\033\\");
    check(t.cursor_code()==3,"style blink independent of DEC 12");
    feed("\033[?12;25h\033[6 q\033[?12$p\033P$q q\033\\");
    reply("\033[?12;1$y\033P1$r6 q\033\\");
    check(t.cursor_code()==5,"force blinking beam");
    feed("\033[?12s\033[?12l");
    check(t.cursor_code()==6,"steady beam");
    feed("\033[?12r\033[!p\033[?12$p");
    reply("\033[?12;1$y");
    feed("\033c\033[?12$p");
    reply("\033[?12;2$y");
    check(t.cursor_code()==3,"reset restores cursor default");
    feed("\033[6 q");
    check(t.cursor_code()==6,"application cursor override");
    feed("\033[0 q");
    check(t.cursor_code()==3,"DECSCUSR reset");
    t.set_cursor_default(8);
    feed("\033[1 q");
    check(t.cursor_code()==7,"hollow blinking block");
    feed("\033[6 q");
    check(t.cursor_code()==6,"beam overrides hollow");
    feed("\033[4 q");
    check(t.cursor_code()==4,"underline overrides hollow");
    feed("\033c\033[2 q");
    check(t.cursor_code()==8,"hollow reset");
    t.set_cursor_default(2);
    check(t.cursor_code()==2,"block after reload");
    termole::Terminal query(20,8);
    query.set_response_handler([&](std::string_view s){replies+=s;});
    for (unsigned char ch : std::string_view("\033[2;6r\033[1;31m\033[5 q\033P$qr\033\\\033P$qm\033\\\033P$q q\033\\\033P$qz\033\\"))
        query.input(ch);
    reply("\033P1$r2;6r\033\\\033P1$r0;1;31m\033\\\033P1$r5 q\033\\\033P0$r\033\\");
    feed("\033P1$r2;6;7r\033\\\033P1$r0;1\am\033\\\033P1$r7 q\033\\\033P1$r0m\033\\tail");
    reply("");
    std::string requests,palette_replies;
    for (unsigned slot=0;slot<256;++slot) {
        requests+="\033]4;"+std::to_string(slot)+";?\033\\";
        unsigned rgb=termole::color_rgb(termole::kIndexedColor|slot);
        char bytes[64];
        std::snprintf(bytes,sizeof bytes,"\033]4;%u;rgb:%04x/%04x/%04x\033\\",slot,
                      (rgb>>16)*257,((rgb>>8)&255)*257,(rgb&255)*257);
        palette_replies+=bytes;
    }
    feed(requests);
    reply(palette_replies);
    feed("\033]4;0;?;1;?\033\\");
    reply(palette_replies.substr(0,52));
    feed("\033]4;0;#123456;1;rgb:f/0/8\a\033]4;0;?;1;?\a");
    reply("\033]4;0;rgb:1212/3434/5656\a\033]4;1;rgb:ffff/0000/8888\a");
    feed("\033]104\a\033]4;0;?;1;?\033\\");
    reply(palette_replies.substr(0,52));
    feed("\033[0;4:3;53;58:2::17:34:51m\033P$qm\033\\");
    reply("\033P1$r0;4:3;53;58;2;17;34;51m\033\\");
    feed("\033c\033]4;5;#112233\a\033]11;#abcdef\a\033[#P");
    feed("\033]4;5;#ffffff\a\033]11;#000000\a\033[#Q\033]4;5;?\a\033]11;?\a\033[#R");
    reply("\033]4;5;rgb:1111/2222/3333\a\033]11;rgb:abab/cdcd/efef\a\033[?0;1#Q");
    feed("\033c");
    termole_style style{};
    style.palette_mask[0]=1u<<5;
    style.palette[5]=0xab1234;
    style.cursor_color=0xff0000;
    style.has_cursor=1;
    t.set_colors({&style,0xab1234,0});
    feed("\033]4;5;?\a\033]10;?\033\\\033]11;?\a\033]12;?\a");
    reply("\033]4;5;rgb:abab/1212/3434\a\033]10;rgb:abab/1212/3434\033\\"
          "\033]11;rgb:0000/0000/0000\a\033]12;rgb:ffff/0000/0000\a");
    feed("\033]12;#112233\a\033]12;?\a\033]112\a\033]12;?\a");
    reply("\033]12;rgb:1111/2222/3333\a\033]12;rgb:ffff/0000/0000\a");
    style.has_cursor=0;
    t.set_colors({&style,0xab1234,0});
    feed("\033]4;255;#224466\a\033]4;255;?\033\\\033]12;?\a");
    reply("\033]4;255;rgb:2222/4444/6666\033\\\033]12;rgb:abab/1212/3434\a");
    feed("\033]52;rgb:0000/0000/0000\a\033]4;256;rgb:0000/0000/0000\a"
         "\033]10;rgb:0000/00\0330/0000\a\033]10;rgb:0000/0000/0000x\030");
    reply("");
    feed("\033c");
    style={};
    style.palette_mask[7]=1u<<31;
    style.palette[255]=style.cursor_color=0xff0000;
    style.has_cursor=1;
    t.set_colors({&style,0xff0000,0xff});
    t.set_default_alpha(0.75f);
    feed("\033[#P");
    style.palette[255]=style.cursor_color=0xff;
    t.set_colors({&style,0xff,0xff0000});
    t.set_default_alpha(1.0f);
    const char *colors="\033]4;255;?\a\033]10;?\a\033]11;?\a\033]12;?\a";
    feed("\033[#Q");
    check(t.dynamic_colors().has_alpha && t.dynamic_colors().background_alpha==0.75f,
          "palette restores pre-reload default opacity");
    feed(colors);
    reply("\033]4;255;rgb:ffff/0000/0000\a\033]10;rgb:ffff/0000/0000\a\033]11;rgb:0000/0000/ffff\a\033]12;rgb:ffff/0000/0000\a");
    feed("\033]104\a\033]110\a\033]111\a\033]112\a");
    check(!t.dynamic_colors().has_alpha,"palette reset uses reloaded opacity");
    feed(colors);
    reply("\033]4;255;rgb:0000/0000/ffff\a\033]10;rgb:0000/0000/ffff\a\033]11;rgb:ffff/0000/0000\a\033]12;rgb:0000/0000/ffff\a");
    feed("\033c\033]17;#ff0000\a\033]11;[25]#808080\a\033[3#P\033[#R\033[2#Q\033[#R\033]17;?\a");
    reply("\033[?3;3#Q\033[?1;3#Q\033]17;rgb:ffff/0000/0000\a");
    feed("\033]17;#0000ff\a\033]111\a\033[#P\033[9#Q\033[#R\033[3#Q\033]17;?\a");
    check(t.dynamic_colors().has_alpha && t.dynamic_colors().background_alpha==0.25f,
          "indexed snapshot retains explicit opacity");
    feed("\033[#Q\033]17;?\a\033[#R");
    check(!t.dynamic_colors().has_alpha,"indexed snapshot uses current default");
    reply("\033[?2;3#Q\033]17;rgb:ffff/0000/0000\a\033]17;rgb:0000/0000/ffff\a\033[?1;3#Q");
    feed("\033[99999#P\033[#P\033[1#\030Q\033[#R");
    reply("\033[?128;128#Q");
    for (unsigned char ch:std::string_view("\033[#Q\033[#R")) query.input(ch);
    reply("\033[?0;0#Q");
    feed("\033c\033[#R");
    reply("\033[?0;0#Q");
    feed("\033]11;[50]#123456\033\\X\033]11;?\a");
    reply("\033]11;rgb:1212/3434/5656\a");
    check(t.dynamic_colors().has_alpha && t.dynamic_colors().background_alpha==0.5f,"OSC 11 alpha");
    feed("\033]11;[0]#ffffff\030\033]11;[bad]#ffffff\a\033]11;rgba:ff/ff/ff/fffgg\a");
    check(t.dynamic_colors().background_alpha==0.5f,"invalid alpha ignored");
    feed("\033]11;rgba:ab/cd/ef/8000\a\033]11;?\033\\");
    reply("\033]11;rgb:abab/cdcd/efef\033\\");
    check(t.dynamic_colors().background_alpha==32768.0f/65535,"RGBA precision");
    feed("\033]11;#334455\a");
    check(!t.dynamic_colors().has_alpha,"plain color clears alpha");
    feed("\033]11;[105]#ffffff\a");
    check(t.dynamic_colors().background_alpha==1,"alpha clamp");
    feed("\033]111\a");
    check(!t.dynamic_colors().has_alpha,"alpha reset");
    for (unsigned char ch:std::string_view("\033]17;?\a\033]19;?\033\\")) query.input(ch);
    reply("\033]17;rgb:2626/5b5b/9898\a\033]19;rgb:ffff/ffff/ffff\033\\");
    feed("\033]17;#abc\a\033]19;rgb:12/345/5678\033\\");
    style.has_selection_fg=style.has_selection_bg=1;
    style.selection_fg=0xff0000;
    style.selection_bg=0x0000ff;
    t.set_colors({&style,0,0});
    const char *selection="\033]17;?\a\033]19;?\033\\";
    feed("\033]17;#fed\030\033]19;rgb:ab//cd\a\033]17;#123456789012345678901234567890\a");
    feed(selection);
    reply("\033]17;rgb:a0a0/b0b0/c0c0\a\033]19;rgb:1212/3434/5656\033\\");
    feed("\033]117\a");
    feed(selection);
    reply("\033]17;rgb:0000/0000/ffff\a\033]19;rgb:1212/3434/5656\033\\");
    feed("\033]119;\033\\");
    feed(selection);
    reply("\033]17;rgb:0000/0000/ffff\a\033]19;rgb:ffff/0000/0000\033\\");
    feed("\033]17;[50]#abcdef\a\033]19;rgba:1234/4567/89ab/ffff\a");
    feed(selection);
    reply("\033]17;rgb:abab/cdcd/efef\a\033]19;rgb:1212/4545/8989\033\\");
    feed("\033]11;[0]#ffffff\a\033c");
    check(!t.dynamic_colors().has_alpha && !t.dynamic_colors().mask,"RIS color reset");
    t.resize(30,4);
    feed("\033c\033[10I\033[6n\033[10Z\033[6n");
    reply("\033[1;25R\033[1;1R");
    feed("\033[3g\033[6G\033H\033[12G\033H\033H\r\033[5I\033[6n\033[9Z\033[6n");
    reply("\033[1;12R\033[1;6R");
    feed("\033[g\r\t\033[6n\033[3g\033[Z\033[6n\t\033[6n");
    reply("\033[1;12R\033[1;12R\033[1;30R");
    t.resize(32,4);
    feed("\r\t\033[6n");
    reply("\033[1;9R");
    feed("\033[3g\033[7G\033H\033[!p\r\033[I\033[6n\r\t\033[6n");
    reply("\033[1;7R\033[1;7R");
    t.resize(32,6);
    feed("\r\033[I\033[6n\r\t\033[6n");
    reply("\033[1;9R\033[1;9R");
    feed("\033[3g\033[2;");
    t.resize(32,7);
    feed("1H\t\033[6n\033[3g\033[?5W\033[I\033[6n\033[H");
    reply("\033[2;9R\033[2;17R");
    feed("\033[5G\033");
    t.resize(32,8);
    feed("H\r\033[I\033[6n\r\t\033[6n\033[2W\r\033[I\033[6n\033[5W\033[4G\033[W\r\033[2I\033[6n");
    reply("\033[1;5R\033[1;5R\033[1;9R\033[1;4R");
    feed("\033[3g\033c\033[999999999999I\033[6n");
    reply("\033[1;25R");

    t.resize(5,4);
    for (auto reset : {"", "\033[!p", "\033c"}) {
        feed(reset);
        feed("\033[?45$p\033[?1035$p");
        reply("\033[?45;1$y\033[?1035;1$y");
        feed("\033[Habcdef\r\b");
        cursor(4,0);
        feed("\033[?45;1035l\033[2;1H\b");
        cursor(0,1);
    }
    t.resize(20,8);
    feed("\033ckeep\033]2;old\a\033[22;2t\033]4;5;#102030\a\033P7q#1~\033\\");
    feed("\033[?1;1000;1004;2004h\033[?1034;1036;1042;737769l\033[>4;2m\033[>11u");
    replies.clear();
    feed("\033[!p\033[?4m\033[?u\033]4;5;?\a\a");
    reply("\033[>4;1m\033[?0u\033]4;5;rgb:1010/2020/3030\a");
    static termole_shell_batch events;
    t.take_shell_events(events);
    check(events.ring && t.ime_enabled() && !t.meta_mode(),"DECSTR bell, IME and Meta");
    feed("\033[?1$p\033[?1000$p\033[?1004$p\033[?2004$p\033[23;2t");
    reply("\033[?1;2$y\033[?1000;2$y\033[?1004;2$y\033[?2004;2$y");
    check(t.title().empty() && t.text(0)=="keep","DECSTR title stack and content");
    t.resize(4,3);
    feed("\033c\033]8;;https://example.org\aabcd\033[!p!");
    auto wrapped=t.snapshot();
    check(t.text(0)=="abcd!" && wrapped.cells[3].link &&
          wrapped.cells[3].link->uri=="https://example.org" && !wrapped.cells[4].link,
          "DECSTR preserves wrap and ends OSC 8");
    t.resize(20,8);
    t.grapheme_default(false);
    feed("\033cnormal\033[>3u\033[?1049hother\033[>7u\033[?2027h\033[?25l\033]22;pointer\a");
    feed("\033[!\030p");
    t.take_shell_events(events);
    check(t.alternate_screen() && events.pointer_shape==TERMOLE_POINTER_HAND,"cancelled DECSTR");
    feed("\033[!p\033[?u\033P$qr\033\\\033[?2027$p\033[?25$p");
    reply("\033[?0u\033P1$r1;8r\033\\\033[?2027;2$y\033[?25;1$y");
    t.take_shell_events(events);
    check(!t.alternate_screen() && t.text(0)=="normal" && events.pointer_shape==TERMOLE_POINTER_TEXT,
          "DECSTR returns to primary and restores pointer");
    feed("\033cmain\033[?1049h\033[Halt\033[?1049;2004h");
    check(t.alternate_screen() && t.bracketed_paste() && t.text(0)=="alt","repeated DECSET 1049");
    feed("\033c\033[?998n\033[?998;1n\033[?998\030n");
    reply("\033[?999;2n");
    t.visibility(true);
    reply("");
    feed("\033[?2033;1042h\033[?998n");
    reply("\033[?999;1n\033[?999;1n");
    t.visibility(false);
    t.visibility(false);
    reply("\033[?999;2n");
    feed("\033[?2033l");
    t.visibility(true);
    reply("");
    feed("\033[?2033h");
    reply("\033[?999;1n");
    feed("\033c\033[?998n");
    t.visibility(false);
    reply("\033[?999;1n");
    feed("\033[?2033h\033[!p\033[?2033$p");
    t.visibility(true);
    reply("\033[?999;2n\033[?2033;2$y");

    // Long OSC 8 identifiers and URIs survive wrapping and a DECCARA edit.
    termole::Terminal a(8,4), b(8,4);
    auto emit=[](termole::Terminal& term,std::string_view data){
        for (unsigned char byte:data) term.input(byte);
    };
    std::string pad(3000,'q'),uri="https://example.org/"+pad;
    std::string open="\033]8;id="+pad+";"+uri+"\a";
    emit(a,open+"123456789"+open+"X\033[2;1;2;2;1$rY");
    auto grid=a.snapshot();
    for (int i:{7,8,9,10}) {
        auto link=grid.cells[i].link;
        check(link && link->uri==uri && link->id==pad,"wrapped OSC 8 identity");
    }
    emit(b,"\033]8;;"+pad+"\aA");
    auto literal=b.snapshot().cells[0].link;
    check(literal && literal->uri==pad && literal->id.empty(),"other terminal uses literal URI");
    emit(a,"\033]8;;https://other/"+std::string(1024*1024,'r')+"\aZ");
    check(!a.snapshot().cells[11].link,"oversized replacement ends the previous OSC 8 link");
    emit(a,"\033]8;;https://valid/\aW");
    auto next=a.snapshot().cells[12].link;
    check(next && next->uri=="https://valid/","OSC 8 recovers after overflow");
    return failures != 0;
}
