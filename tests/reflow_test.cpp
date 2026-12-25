#include "core/terminal.h"
#include "core/utf8.h"
#include <termole/core.h>
#include <cstdio>

using namespace termole;
static int failures;
static void check(bool ok, const char *what)
{
    if (!ok) { std::fprintf(stderr,"FAIL: %s\n",what); ++failures; }
}

static void feed(Terminal& t, std::string_view bytes)
{
    Utf8Decoder decoder;
    decoder.feed(bytes.data(), bytes.size(), [&](char32_t cp) { t.input(cp); });
}

static void validate(const Snapshot& s)
{
    check(s.cursor_row < s.rows && s.cursor_column < s.columns, "cursor bounds");
    for (size_t i=0; i<s.cells.size(); ++i) {
        auto& c = s.cells[i];
        if (c.continuation) check(i % s.columns && s.cells[i-1].width == 2, "wide lead");
        if (c.width == 2) check(i % s.columns + 1 < s.columns && s.cells[i+1].continuation, "wide tail");
    }
}

int main()
{
    {
        Terminal t(4,4);
        feed(t,"abcd\r\nefghij\r\nk");
        check(t.text() == "abcd\nefghij\nk","exact fit versus soft wrap");
        check(t.selection_text(3,0,0,1) == "bcd\nefghij\nk","reverse selection");
        t.resize(9,4);
        check(t.text() == "abcd\nefghij\nk","merge only wrapped rows");
        feed(t,"!");
        check(t.text() == "abcd\nefghij\nk!","cursor after widening");
    }
    {
        Terminal t(4,3);
        feed(t,"abc界d");
        check(t.text() == "abc界d" && t.selection_text(0,0,1,2) == "abc界d","skip wide spacer");
        check(t.selection_text(1,1,1,1) == "界","select continuation");
        t.resize(6,3);
        check(t.snapshot().cursor_column == 5 && t.snapshot().cursor_row == 0,"repacked exact fit");
        feed(t,"!");
        check(t.text() == "abc界d!" && t.snapshot().cursor_row == 1,"pending wrap after resize");
        t.resize(3,4);
        validate(t.snapshot());
        check(t.text() == "abc界d!","preserve after narrowing");
    }
    {
        Terminal t(4,2);
        feed(t,"0123456789abC");
        check(t.scrollback_text() == "01234567","join wrapped history");
        check(t.selection_text(0,0,3,0) == "0123456789abC","join history and active");
        t.resize(7,2);
        check(t.scrollback_line_count() == 0 && t.text() == "0123456789abC","pull history onto screen");
        t.resize(3,2);
        check(t.selection_text(0,0,4,0) == "0123456789abC","push to history");
        feed(t,"\033[?1049hALT");
        t.resize(8,3);
        check(t.text() == "ALT","alternate grid independent");
        feed(t,"\033[?1049l!");
        check(t.text() == "0123456789abC!","primary reflows behind alternate screen");
    }
    {
        Terminal t(4,5);
        feed(t,"abc \033[31m\033]8;id=q;https://example.org\a界e\u0301f\033]8;;\a!");
        for (int cols : {3,9,2,7,4,20}) {
            t.resize(cols,8);
            validate(t.snapshot());
            check(t.text() == "abc 界e\u0301f!", "significant spaces and combining marks");
        }
        auto s = t.snapshot();
        check(s.cells[4].link && s.cells[4].link == s.cells[5].link &&
              s.cells[4].link->id == "q" && color_slot(s.cells[4].foreground) == 2,
              "reflow preserves link and style");
    }
    {
        Terminal t(4,5);
        feed(t,"ab\r\n12345\r\nz\033[2;1H\033[L");
        check(t.text() == "ab\n\n12345\nz","insert line moves wrap");
        feed(t,"\033[M");
        check(t.text() == "ab\n12345\nz","delete line moves wrap");
        feed(t,"\033[2J\033[H1234\r\n5");
        check(t.text() == "1234\n5","clear old wraps");
    }
    {
        termole_vt *vt = nullptr;
        if (termole_vt_create(4,2,&vt) != TERMOLE_CORE_OK) return 1;
        termole_vt_feed(vt,"abcdefghi",9);
        char text[32];
        size_t len = 0;
        check(termole_vt_selection_text(vt,0,0,2,0,nullptr,0,&len) == TERMOLE_CORE_OUT_OF_SPACE &&
              len == 9,"selection byte count");
        check(termole_vt_selection_text(vt,0,0,2,0,text,sizeof text,&len) == TERMOLE_CORE_OK &&
              std::string_view(text,len) == "abcdefghi","C selection joins history");
        check(termole_vt_history_text(vt,text,sizeof text,&len) == TERMOLE_CORE_OK &&
              std::string_view(text,len) == "abcd","C history text");
        termole_vt_free(vt);
    }
    {
        termole_vt *vt = nullptr;
        if (termole_vt_create(12,2,&vt) != TERMOLE_CORE_OK) return 1;
        auto send = [&](std::string_view bytes) { termole_vt_feed(vt, bytes.data(), bytes.size()); };
        char text[128];
        size_t size = 0;
        auto visible = [&] {
            check(termole_vt_text(vt,text,sizeof text,&size) == TERMOLE_CORE_OK,"visible text");
            return std::string(text,size);
        };
        auto selected = [&] {
            if (termole_vt_selected_text(vt,text,sizeof text,&size) != TERMOLE_CORE_OK) return std::string{};
            return std::string(text,size);
        };
        send("one\r\ntwo\r\nthree\r\nfour\r\nfive");
        termole_vt_scroll(vt,-2);
        check(visible() == "two\nthree","scroll page up");
        const termole_frame *frame = nullptr;
        termole_vt_frame(vt,&frame);
        check(!frame->cursor_visible,"history hides cursor");
        termole_vt_select(vt,0,0,0,2);
        termole_vt_scroll(vt,-500);
        check(visible() == "one\ntwo","clamp to top");
        termole_vt_frame(vt,&frame);
        check(!frame->cells[0].selected && frame->cells[12].selected,"selection follows history");
        termole_vt_scroll(vt,2);
        termole_vt_scroll(vt,500);
        termole_vt_frame(vt,&frame);
        check(visible() == "four\nfive" && selected() == "two","selection survives scroll to bottom");
        check(frame->cursor_visible && frame->cursor_column == 4 && frame->cursor_row == 1,"restore cursor");
        termole_vt_scroll(vt,-2);
        send("\r\nsix");
        check(visible() == "two\nthree" && selected() == "two","output preserves scrolled view");
        send("\033ca中bc\r\nnext");
        termole_vt_select(vt,0,3,0,2);
        check(selected() == "中b","reverse wide selection");
        termole_vt_select(vt,0,0,0,1);
        termole_vt_frame(vt,&frame);
        check(selected() == "a中" && frame->cells[2].selected,"forward wide selection");
        termole_vt_clear_selection(vt);
        check(termole_vt_selected_text(vt,text,sizeof text,&size) == TERMOLE_CORE_INVALID_STATE,"clear selection");
        for (std::string id : {"47","1047","1049"}) {
            send("\033cmain");
            termole_vt_select(vt,0,0,0,2);
            std::string enter = "\033[?" + id + "h";
            for (char ch : enter) send(std::string_view(&ch,1));
            check(termole_vt_selected_text(vt,text,sizeof text,&size) == TERMOLE_CORE_INVALID_STATE,"cancel primary selection");
            send("\033[Halt");
            termole_vt_select(vt,0,0,0,2);
            send(enter);
            check(selected() == "alt","repeated entry retains selection");
            send("\033[?47l");
            check(termole_vt_selected_text(vt,text,sizeof text,&size) == TERMOLE_CORE_INVALID_STATE,"cancel alternate selection");
            send("\033[?47h");
            check(termole_vt_selected_text(vt,text,sizeof text,&size) == TERMOLE_CORE_INVALID_STATE,"no stale selection on reentry");
        }
        send("\033cpast\r\nfirst\r\nlast");
        termole_document_state before{}, during{}, after{};
        termole_vt_document_state(vt,&before);
        send("\033[?1049h\033[Halt");
        termole_vt_scroll(vt,-500);
        termole_vt_document_state(vt,&during);
        check(before.history == 1 && during.history == 0 && before.generation != during.generation,
              "alternate has independent document");
        check(visible() == "alt","cannot scroll into primary history");
        check(termole_vt_history_text(vt,text,sizeof text,&size) == TERMOLE_CORE_OK && !size,
              "alternate history text empty");
        send("\033[3J\033[?1049l");
        termole_vt_document_state(vt,&after);
        check(after.generation != before.generation && after.history == 1 &&
              termole_vt_history_text(vt,text,sizeof text,&size) == TERMOLE_CORE_OK &&
              std::string_view(text,size) == "past","alternate ED3 preserves primary history");
        termole_vt_select(vt,0,1,0,3);
        check(visible() == "first\nlast" && selected() == "irs","viewport coordinates");
        check(termole_vt_select(vt,0,0,0,12) == TERMOLE_CORE_INVALID_ARGUMENT,"reject invalid viewport column");
        termole_vt_free(vt);
    }
    return failures != 0;
}
