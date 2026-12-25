#include "core/terminal.h"
#include <iostream>
#include <cstdio>
#include <string>

int main()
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
    auto cursor = [&](int x, int y) {
        auto frame = t.snapshot();
        check(frame.cursor_column == x && frame.cursor_row == y, "insertion cell");
    };
    auto reply = [&](std::string_view expected) {
        check(replies == expected, "ordered mode replies");
        replies.clear();
    };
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
    reply("\033[?0u\033[?11u\033[?0u\033[>0;0m\033[>1;1m\033[>2;1m\033[>4;1m\033[>4;2m\033[>4;1m\033P>|Termole(" TERMOLE_VERSION_STRING ")\033\\");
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
    return failures != 0;
}
