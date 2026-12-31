#include "core/terminal.h"
#include "core/utf8.h"
#include <cstdio>
#include <array>

using namespace termole;
namespace termole {
size_t test_osc_capacity(const Terminal& t) noexcept { return t.osc_payload_.capacity(); }
}

static int failures;
static void check(bool ok, const char *name)
{
    if (!ok) { std::fprintf(stderr,"%s failed\n", name); ++failures; }
}

static void feed(Terminal& t, std::string_view bytes)
{
    Utf8Decoder d;
    for (const char &c : bytes)
        d.feed(&c, 1, [&](char32_t cp) { t.input(cp); });
}

int rectangle_test(int,char**)
{
    for (std::string edge : {"abcd","ab界","abcé","abce\u0301"}) {
        Terminal t(4,4);
        feed(t,"\033[4;2H\0337\033[H\033[31m" + edge + "\033[32m\033[88;3;1;3;2$x!");
        auto s = t.snapshot();
        check(s.cursor_column == 1 && s.cursor_row == 1 && t.text().starts_with(edge), "retain edge");
        check(color_slot(s.cells[3].foreground) == 2 && color_slot(s.cells[4].foreground) == 3,
              "edge and active foreground");
        feed(t,"\0338");
        check(t.snapshot().cursor_column == 1 && t.snapshot().cursor_row == 3, "retained save slot");
    }
    const char *ops[] = {"88;1;4;1;4$x","1;4;1;4$z","1;1;1;1;1;1;4;1$v","1;4;1;4;1$r","1;4;1;4;7$t"};
    for (int i = 0; i < 5; ++i) {
        Terminal t(4,3);
        feed(t,std::string("\033[4habcd\033[") + ops[i] + "!");
        auto s = t.snapshot();
        check(s.cursor_row == 1 && s.cursor_column == 1 && s.cells[4].character == '!', "pending wrap");
        check(t.text() == std::string("abc") + "X add"[i] + "!", "logical line after edge edit");
        check((s.cells[3].character ? s.cells[3].character : ' ') == U"X add"[i], "edited edge");
        if (i == 3) check(s.cells[3].attributes & kAttrBold,"edited bold");
        if (i == 4) check(s.cells[3].attributes & kAttrInverse,"edited inverse");
    }
    {
        Terminal t(10,4);
        feed(t,"\033[1;31mabcd\033[0m\r\nefg瓦\r\nhijk\033[3;38;2;2;4;8m\033[1;1;3;5;1;2;2;1$v");
        auto s = t.snapshot();
        check(s.cells[11].attributes == kAttrBold && s.cells[11].foreground == s.cells[0].foreground, "copy style");
        check(t.text() == "abcd\neabcd\nhefg瓦\n hijk","overlapping rows");
        feed(t,"!");
        auto c = t.snapshot().cells[24];
        check(c.attributes == kAttrItalic && c.foreground == 0x020408 && t.text() == "abcd\neabcd\nhefg!\n hijk",
              "active pen and wide overwrite");
    }
    {
        Terminal t(8,3);
        feed(t,"abcdef\r\n12345678\r\n瓦xy\033[1;1;1;5;1;1;2;1$v\033[1;1;1;5;2;2;1;1$v\033[3;1;3;4;1;2;8;1$v");
        check(t.text() == "aabcde\n1234567\n瓦xy","overlap and clipped destination");
        feed(t,"\033[3;2;3;3;1;1;1;1$v");
        check(t.text().starts_with(" xbcde"),"clipped leading continuation");
    }
    {
        Terminal t(8,3);
        feed(t,"瓦\033[1;6H瓦\033[1;2;2;6;7$r\033[2;3;2;4;7$t");
        auto s = t.snapshot();
        for (int i = 0; i < 8; ++i) {
            check(bool(s.cells[i].attributes & kAttrInverse) == (i >= 2 && i < 5), "do not split wide style");
            check(bool(s.cells[i+8].attributes & kAttrInverse) == (i == 1 || i == 4 || i == 5), "reverse blank style");
        }
        check(t.text().starts_with("瓦   瓦"),"wide glyphs retained");
    }
    {
        Terminal t(10,3);
        feed(t,"\033[3;38;5;124;48;2;5;6;7;58;5;4mabcde\033[1;2;1;4;1;4;5;7$r");
        auto s = t.snapshot();
        const int styled = kAttrItalic | kAttrBold | kAttrUnderline | kAttrBlink | kAttrInverse;
        check(s.cells[1].attributes == styled,"set individual flags");
        feed(t,"\033[1;2;1;2;0$t\033[1;3;1;3;22;24;25;27$r!");
        s = t.snapshot();
        for (int i = 0; i < 6; ++i) {
            const auto& c = s.cells[i];
            check(c.attributes == (i == 3 ? styled : kAttrItalic) && color_slot(c.foreground) == 125 &&
                  c.background == 0x050607 && color_slot(c.underline_color) == 5, "preserve unrelated style");
        }
    }
    {
        Terminal t(10,4);
        feed(t,"abcdef\r\nghijkl\r\nmnopqr\0337\033[4;1H\033[88;1;2;2;4$x\033[2;3;3;4$z");
        check(t.snapshot().cursor_column == 0 && t.snapshot().cursor_row == 3, "cursor after fill and erase");
        feed(t,"\0338!");
        check(t.text() == "aXXXef\ngX  kl\nmn  qr!", "saved cursor after fill and erase");
    }
    {
        Terminal t(8,4);
        feed(t,"first\r\nabcdef\r\nghijkl\r\nlast\033[2;3r\033[?6h\033[4h");
        feed(t,"\033[233;1;2;99;3$x\033[1;5;1;4$z\033[0$x\033[65;1;1;1;1;1$x!");
        check(t.text() == "first\n!aéédef\ngééjkl\nlast", "origin, margins and invalid rectangles");
        feed(t,"\033cAB\033]88;" + std::string(5000,'x') + "\a\033[1;1;1;2;1$r");
        check(t.snapshot().cells[0].attributes & kAttrBold, "oversized unrelated OSC");
        feed(t,"\033[$z");
        check(t.text().empty(),"default full erase");
    }
    {
        Terminal t(4,3);
        feed(t,"\033]8;;https://example.org\aabcd\033]8;;\a\033[2;1;2;4$z");
        auto edge = t.snapshot().cells[3];
        check(edge.link && edge.link->uri == "https://example.org","linked edge outside erase");
        feed(t,"\033c\033]8;;https://example.org\a\033[1\"qabcd\033[0\"q\033]8;;\a\033[1;1;1;4;1$r!");
        auto s = t.snapshot();
        check(s.cursor_row == 1 && !s.cells[4].link && !s.cells[4].protected_cell,"wrapped pen");
        for (int i = 0; i < 4; ++i)
            check(s.cells[i].protected_cell && s.cells[i].link &&
                  s.cells[i].link->uri == "https://example.org","preserve protected links");
        feed(t,"\033[H\033[?2K");
        check(t.text().starts_with("abcd"),"selective line erase");
    }
    {
        Terminal t(12,3);
        feed(t,"\033]8;id=a;https://x\aab\033]8;id=b;https://x\acd\033]8;;https://x\aef\033]8;;\a");
        for (auto op : {"\033[1;1;1;6;1$r","\033[1;1;1;6;7$t"}) {
            feed(t,op);
            auto s = t.snapshot();
            check(s.cells[1].link && s.cells[1].link->id == "a" &&
                  s.cells[2].link && s.cells[2].link->id == "b" &&
                  s.cells[4].link && s.cells[4].link->id.empty(),"preserve adjacent link IDs");
        }
        feed(t,"\033cAB\033]8;id=42;https://example.org\033\\\033[1\"q\033[1;1;1;2;1;2;1;1$v!");
        auto s = t.snapshot();
        check(!s.cells[12].link && !s.cells[12].protected_cell && s.cells[2].link &&
              s.cells[2].link->uri == "https://example.org","copy independent of active pen");
        feed(t,"\033[?2J");
        check(t.text() == "  !","selective display erase");
    }
    {
        Terminal t(40,3);
        // Keep every link reachable, including those that have scrolled into history.
        const std::string path(4096,'x');
        auto uri_for=[&](int i) { return "https://example.org/"+std::to_string(i)+"/"+path; };
        std::vector<std::weak_ptr<const Hyperlink>> links;
        for (int i=0;i<2049;++i) {
            feed(t,"\033]8;;https://example.org/"+std::to_string(i)+"/");
            feed(t,path);
            feed(t,"\aA");
        }
        for (int i=0;i<2049;++i) {
            const auto& cell=t.document_cell(i/40,i%40);
            check(cell.link && cell.link->uri==uri_for(i),"distinct OSC 8 link in document");
            links.emplace_back(cell.link);
        }
        feed(t,"\033cB");
        check(!t.document_cell(0,0).link && !t.scrollback_line_count(),"RIS clears active link");
        for (const auto& link : links) check(link.expired(),"RIS releases OSC 8 link storage");
    }
    {
        Terminal t(40,3);
        for (std::string params : {"","id=abc"}) {
            size_t max = 2046 - params.size();
            for (size_t size : std::array<size_t,6>{max,max+1,4093-params.size(),5000,16385,65537}) {
                std::string data(size,'x');
                for (std::string end : {"\a","\033\\","\030"}) {
                    feed(t,"\033[H\033]8;;https://old\aA\033]8;" + params + ";");
                    for (size_t offset=0;offset<size;offset+=997)
                        feed(t,std::string_view(data).substr(offset,997));
                    check(test_osc_capacity(t)>=size,"long OSC 8 buffered before terminator");
                    feed(t,end);
                    check(test_osc_capacity(t)==std::u32string{}.capacity(),"release long OSC 8 at terminator");
                    feed(t,"B\033]8;;https://new\aC\033]8;;\a");
                    auto s = t.snapshot();
                    check(s.cells[1].link && s.cells[1].link->uri == (end == "\030" ? "https://old" : data)
                          && s.cells[2].link && s.cells[2].link->uri == "https://new","long OSC 8 split and cancel");
                }
            }
        }
        std::string params = "id=分组", uri = "https://example.org/";
        uri += std::string(2046 - params.size() - uri.size() - 3,'x') + "界";
        feed(t,"\033c\033]8;" + params + ";" + uri + "\033\\A\033]8;" + params + ";" +
             uri + "y\033\\B\033]8;;https://next\aC");
        auto s = t.snapshot();
        check(s.cells[0].link && s.cells[0].link->uri == uri && s.cells[0].link->id == "分组" &&
              s.cells[1].link && s.cells[1].link->uri == uri + "y" &&
              s.cells[2].link && s.cells[2].link->uri == "https://next","split UTF-8 boundary");
        feed(t,"\033c\033]8;;https://example.org/target\033\\中label\033]8;;\033\\ plain");
        s = t.snapshot();
        check(s.cells[1].link && s.cells[1].link == s.cells[0].link &&
              s.cells[1].link->uri == "https://example.org/target" &&
              !(s.cells[0].attributes & kAttrUnderline) && !s.cells[9].link,"wide link and closing marker");
        const std::string long_uri = "https://example.org/" + std::string(1980,'x');
        feed(t,"\033c\033]8;id=first;https://example.org\alabel\033]8;;\a plain"
               "\033]8;;https://example.org\aother\033]8;;\a\r\n"
               "\033[1;34m\033]8;id=styled;https://example.org\aa b\033]8;;\a"
               "\033[3;1H\033]8;id=long;" + long_uri + "\aabc\033]8;;\a");
        s = t.snapshot();
        check(s.cells[2].link && s.cells[2].link->id == "first" &&
              s.cells[12].link && s.cells[12].link->id.empty() &&
              s.cells[41].link && s.cells[41].link->id == "styled" &&
              s.cells[80].link && s.cells[80].link->id == "long" &&
              s.cells[80].link->uri == long_uri,"styled and long links");
    }
    return failures != 0;
}
