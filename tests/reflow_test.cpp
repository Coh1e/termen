#include "core/terminal.h"
#include "core/utf8.h"
#include "gui/mouse.h"
#include <termole/core.h>
#include <cstdio>
#include <cstdlib>
#include <new>

// Count allocation requests only inside resize(). In the failure sweep
// throw once, then allow inspection of the same terminal and its metadata.
static thread_local int fail_after = -1;
static thread_local size_t *allocated;
void *operator new(std::size_t n)
{
    if (fail_after >= 0 && fail_after-- == 0) throw std::bad_alloc();
    if (allocated) *allocated += n;
    if (auto *p = std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}
void operator delete(void *p) noexcept { std::free(p); }
void operator delete(void *p, std::size_t) noexcept { std::free(p); }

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
        Terminal t(8,4);
        feed(t,"\033[2;1H\033[44m\033[2K\033[0m\033[H");
        const auto blue=t.snapshot().cells[8].background;
        check(blue!=kColorDefault,"erase uses active background");
        for (int cols : {4,8,12}) {
            t.resize(cols,4);
            const auto s=t.snapshot();
            for (int i=0;i<8;++i)
                check(!s.cells[cols+i].character && s.cells[cols+i].background==blue,
                      "reflow preserves erased colored cells below cursor");
            check(s.cells[cols+8].background==kColorDefault,"reflow leaves padding uncolored");
        }
    }
    {
        Terminal t(64,3,4096);
        const std::string row = std::string(64,'x') + "\r\n";
        for (int i=0;i<1024;++i) feed(t,row);
        const auto before = t.text(-1);
        size_t bytes = 0;
        int tracked = 500;
        allocated = &bytes;
        t.resize(32,3,&tracked);
        allocated = nullptr;
        // Allow for deque nodes and allocator differences while ruling out
        // even a single complete expansion of the ASCII history.
        check(bytes && bytes < 1024u*64*sizeof(Cell)/2,"compact history during reflow");
        check(tracked==1000 && t.document_wrap(1000)==32 && !t.document_wrap(1001) &&
              t.text(-1)==before,"packed history splits without losing row anchors");
        t.resize(64,3,&tracked);
        check(tracked==500 && t.text(-1)==before,"packed history rejoins");
    }
    for (bool alternate : {false,true}) {
        bool completed = false;
        for (int i=0;i<256 && !completed;++i) {
            Terminal t(20,4,20);
            feed(t,"first\r\n\033]133;A\aabcdefghijklmnopqrst\r\nthird\r\nfourth\r\nfifth");
            const auto primary = t.text(-1);
            if (alternate) feed(t,"\033[?1049hA\r\nB\r\nC\r\nD\r\nE");
            const auto before = t.text(-1);
            const auto generation = t.screen_generation();
            int tracked = 2;
            fail_after = i;
            try {
                t.resize(18,2,&tracked);
                completed = true;
            } catch (const std::bad_alloc&) {}
            fail_after = -1;
            if (completed) {
                check(i>0 && tracked==3,"resize remaps row only after allocations succeed");
                if (alternate) {
                    check(t.text()=="B\nC","rotated alternate grid survives shrink");
                    feed(t,"\033[?1049l");
                }
                check(t.text(-1)==primary,"successful resize after allocation sweep");
                break;
            }
            check(t.screen_generation()==generation && tracked==2 && t.text(-1)==before &&
                  t.snapshot().rows==4,"failed resize leaves original screen intact");
            if (alternate) feed(t,"\033[?1049l");
            check(t.text(-1)==primary,"failed resize preserves primary history");
            feed(t,"\r\nsixth");
            check(t.prompt_offset(0,-1)==1,"failed resize preserves prompt after scroll");
        }
        check(completed,"resize allocation sweep reached success");
    }
    {
        Terminal t(12,3);
        const std::string value="跨列组合文本-abcdefghijklmnopqrstuvwxyz";
        const auto suffix=U"列组合文本-abcdefghijklmnopqrstuvwxyz";
        feed(t,"\033]66;w=3;"+value+"\a\033]66;w=1;"+value+"\033\\!");
        auto held=t.snapshot();
        const auto *storage=held.cells[0].combining.begin();
        check(held.cursor_column==5 && held.cells[0].width==3 && held.cells[3].width==1 &&
              held.cells[0].combining==suffix && storage==held.cells[3].combining.begin(),
              "OSC 66 width does not duplicate long composition storage");
        t.resize(9,3);
        check(t.document_cell(0,0).combining.begin()==storage &&
              t.document_cell(0,3).combining.begin()==storage,"reflow preserves shared suffix");
        feed(t,"\033c");
        check(t.snapshot().cells[0].combining.empty() && held.cells[0].combining==suffix,
              "reset retires compositions without invalidating held text");
        feed(t,"\033]66;w=1;"+value+"\a");
        check(t.document_cell(0,0).combining.begin()!=storage,"reset clears composition lookup");
        held.cells[3].combining.push_back(U'!');
        check(held.cells[0].combining==suffix && held.cells[3].combining.back()==U'!',
              "extending one shared composition preserves siblings");
    }
    {
        Terminal t(4,3,300);
        // More distinct live suffixes than lookup slots. Eviction must
        // never substitute a different string or invalidate history.
        for (int i=0;i<300;i++)
            feed(t,"\033]66;w=1;xpayload-"+std::to_string(i)+"\a\r\n");
        for (int i=0;i<300;i++) {
            auto expected="payload-"+std::to_string(i);
            check(t.document_cell(i,0).combining==std::u32string(expected.begin(),expected.end()),
                  "composition lookup eviction preserves history");
        }
    }
    for (unsigned limit : {0u, 1u, 31u, 1000u}) {
        Terminal t(80, 3, limit);
        const auto empty_capacity = Cell{}.combining.capacity();
        const unsigned count = limit ? limit : 1;
        for (unsigned pass = 0; pass < 4; ++pass) {
            const bool marked = pass % 2 == 0;
            for (unsigned row = 0; row < count; ++row) {
                // Reuse the same lengths once, then reverse the pattern.
                const unsigned width = (row + pass / 2) % 2 ? 1 : 79;
                std::string line = "\033[H";
                for (unsigned col = 0; col < width; ++col) {
                    line += marked ? 'a' : 'b';
                    if (marked) line += "\u0301\u0302\u0303\u0304\u0305\u0306\u0307\u0308";
                }
                feed(t, line + "\033[S");
            }
            check(t.scrollback_line_count() == limit && t.evicted_lines() == count * (pass+1) - limit,
                  "mixed length scrollback remains bounded");
            for (unsigned row = 0; row < limit; ++row) {
                const unsigned width = (row + pass / 2) % 2 ? 1 : 79;
                const auto& last = t.document_cell(row, width-1);
                check(last.character == (marked ? 'a' : 'b') &&
                      last.combining.size() == (marked ? 8u : 0u) &&
                      !t.document_cell(row, width).character, "mixed length history text");
                if (!marked) check(last.combining.capacity() == empty_capacity,
                                   "plain history releases cluster storage");
            }
            check(t.document_cell(limit,0).combining.capacity() == empty_capacity,
                  "live row releases cluster storage");
        }
    }
    {
        Terminal t(4,2,1);
        feed(t,"abcd\033[S\033[H\033]133;A\a\033]8;;https://a.org\a"
               "中e\u0301\u0302\u0303\u0304Z\033]8;;\a!");
        feed(t,"\033[S");
        const auto held=t.snapshot(1);
        validate(held);
        check(t.scrollback_line_count()==1 && t.evicted_lines()==1 &&
              t.document_wrap(0)==4 && t.prompt_offset(0,-1)==1,"recycled history row metadata");
        check(held.cells[0].link && held.cells[0].link->uri=="https://a.org" &&
              held.cells[1].continuation && held.cells[2].combining==U"\u0301\u0302\u0303\u0304",
              "recycled history retains link, wide glyph and combining marks");
        feed(t,"\033[H1234\033[S");
        const auto plain=t.snapshot(1);
        check(t.document_cell(0,2).combining.capacity()==Cell{}.combining.capacity(),
              "recycled history releases retired combining storage");
        check(!t.document_wrap(0) && !t.prompt_offset(0,-1) && t.evicted_lines()==2,
              "retired prompt and wrap cleared");
        for (int i=0;i<4;i++)
            check(plain.cells[i].character==U'1'+i && !plain.cells[i].link &&
                  !plain.cells[i].continuation && plain.cells[i].combining.empty(),
                  "plain history replaces previous contents");
        check(held.cells[0].link && held.cells[2].combining.size()==4,"held snapshot survives recycling");
        feed(t,"\033[Hxy\r\nzz\033[2S");
        check(t.evicted_lines()==4 && t.scrollback_text()=="zz","batch scroll beyond history limit");
    }
    {
        Terminal t(8,4);
        auto rows = [&](std::u32string_view expected) {
            const auto s = t.snapshot();
            validate(s);
            for (size_t i=0;i<expected.size();++i)
                check(s.cells[i*s.columns].character==expected[i],"logical row after scroll");
        };
        feed(t,"a\r\nb\r\nc\r\nd\r\ne");
        rows(U"bcde");
        check(t.snapshot(1).cells[0].character=='a',"rotated history");
        feed(t,"\033[2S");
        rows(U"de");
        check(t.snapshot(2).cells[0].character=='b',"multi-line scroll history");
        feed(t,"\033[3;1Hf\r\ng\033[2;4r\033[S");
        rows(U"dfg");
        feed(t,"\033[r\033[4;1Hh\r\ni\033[?1049h1\r\n2\r\n3\r\n4\r\n5");
        rows(U"2345");
        feed(t,"\033[?1049l");
        rows(U"fghi");
        feed(t,"\033[4;1H\r\nj");
        t.resize(9,4);
        rows(U"ghij");
    }
    {
        termole_vt *vt=nullptr;
        if (termole_vt_create(8,2,&vt)!=TERMOLE_CORE_OK) return 1;
        const char lines[]="past\r\nfirst\r\nlast";
        check(termole_vt_feed(vt,lines,sizeof lines-1)==TERMOLE_CORE_OK,"feed viewport sample");
        char text[64];
        size_t size=0;
        check(termole_vt_text_at(vt,-1,text,sizeof text,&size)==TERMOLE_CORE_OK &&
              std::string_view(text,size)=="past\nfirst\nlast","complete document includes history");
        check(termole_vt_text_at(vt,0,text,sizeof text,&size)==TERMOLE_CORE_OK &&
              std::string_view(text,size)=="first\nlast","visible text excludes history");
        check(termole_vt_select(vt,0,1,0,3)==TERMOLE_CORE_OK &&
              termole_vt_selected_text(vt,text,sizeof text,&size)==TERMOLE_CORE_OK &&
              std::string_view(text,size)=="irs","selection uses visible row zero");
        check(termole_vt_select(vt,0,0,0,8)==TERMOLE_CORE_INVALID_ARGUMENT,
              "reject selection beyond the last column");
        termole_vt_free(vt);
    }
    for (int width : {80,210}) {
        Terminal t(80,24);
        for (int i=0;i<26;++i) feed(t,"history\r\n");
        for (int i=0;i<23;++i) feed(t,"listing\r\n");
        feed(t,"cmd>");
        t.resize(width,50);
        feed(t,"\033[24;5Hls");
        check(t.text().find("cmd>ls") != std::string::npos &&
              t.text().find("history") == std::string::npos &&
              t.scrollback_line_count() == 26,"growing ConPTY keeps prompt at live row");
    }
    {
        termole_vt *vt=nullptr;
        if (termole_vt_create(6,4,&vt)!=TERMOLE_CORE_OK) return 1;
        const char input[]="abcdefghiJKL\r\n中a文z";
        check(termole_vt_feed(vt,input,sizeof input-1)==TERMOLE_CORE_OK,"block input");
        for (int y : {0,2}) for (int x : {1,3}) {
            check(termole_vt_drag(vt,y,x,TERMOLE_DRAG_BLOCK)==TERMOLE_CORE_OK &&
                  termole_vt_drag(vt,2-y,4-x,TERMOLE_DRAG_UPDATE)==TERMOLE_CORE_OK,"block drag");
            check(termole_vt_drag(vt,0,6,TERMOLE_DRAG_BLOCK)==TERMOLE_CORE_INVALID_ARGUMENT,
                  "invalid block preserves range");
            char text[64];
            size_t size=0;
            check(termole_vt_selected_text(vt,text,sizeof text,&size)==TERMOLE_CORE_OK &&
                  std::string_view(text,size)=="bcd\nhiJ\n中a文","block text");
            const termole_frame *frame=nullptr;
            if (termole_vt_frame(vt,&frame)!=TERMOLE_CORE_OK) return 1;
            for (int i=0;i<24;++i)
                check(bool(frame->cells[i].selected)==(i<12 ? i%6>=1 && i%6<=3 : i<17),"block frame");
        }
        termole_vt_free(vt);
    }
    {
        termole_vt *vt=nullptr;
        auto send=[&](std::string_view s) {
            check(termole_vt_feed(vt,s.data(),s.size())==TERMOLE_CORE_OK,"extension input");
        };
        auto selected=[&]() {
            char buf[128]; size_t n=0;
            if (termole_vt_selected_text(vt,buf,sizeof buf,&n)!=TERMOLE_CORE_OK) return std::string{};
            return std::string(buf,n);
        };
        if (termole_vt_create(10,3,&vt)!=TERMOLE_CORE_OK) return 1;
        send("012345\r\nabcdef\r\nABCDEF");
        check(termole_vt_drag(vt,2,0,TERMOLE_DRAG_EXTEND)==TERMOLE_CORE_INVALID_STATE,"no range");
        termole_vt_drag(vt,0,1,TERMOLE_DRAG_BLOCK);
        termole_vt_drag(vt,1,3,TERMOLE_DRAG_UPDATE);
        check(termole_vt_drag(vt,2,0,TERMOLE_DRAG_EXTEND_CELL)==TERMOLE_CORE_INVALID_STATE &&
              selected()=="123\nbcd","forced cell leaves block intact");
        termole_vt_drag(vt,2,0,TERMOLE_DRAG_EXTEND);
        check(selected()=="0123\nabcd\nABCD","nearest block corner");
        send("\033c");
        check(termole_vt_drag(vt,2,0,TERMOLE_DRAG_UPDATE)==TERMOLE_CORE_INVALID_STATE,"reset pivot");
        termole_vt_free(vt);
        if (termole_vt_create(12,2,&vt)!=TERMOLE_CORE_OK) return 1;
        send("ab中文cd");
        termole_vt_select(vt,0,1,0,4);
        termole_vt_drag(vt,0,0,TERMOLE_DRAG_EXTEND);
        termole_vt_drag(vt,0,6,TERMOLE_DRAG_UPDATE);
        check(selected()=="文c","cross wide pivot");
        termole_vt_free(vt);
        if (termole_vt_create(20,2,&vt)!=TERMOLE_CORE_OK) return 1;
        send("one two three\r\nfour five");
        termole_vt_drag(vt,0,4,TERMOLE_DRAG_WORD);
        check(selected()=="two","double click word");
        termole_vt_drag(vt,0,10,TERMOLE_DRAG_EXTEND);
        check(selected()=="two three","extend by words");
        termole_vt_drag(vt,0,5,TERMOLE_DRAG_EXTEND_CELL);
        check(selected()=="wo three","adjust nearer endpoint");
        send("\r\nsix");
        termole_vt_drag(vt,0,2,TERMOLE_DRAG_UPDATE);
        check(selected()=="e\nfou","cross pivot after scroll");
        termole_vt_drag(vt,0,0,TERMOLE_DRAG_END);
        check(termole_vt_drag(vt,0,4,TERMOLE_DRAG_UPDATE)==TERMOLE_CORE_INVALID_STATE,"end pivot");
        termole_vt_free(vt);
    }
    {
        mouse_clicks clicks{};
        auto press=[&](int x,int dbl,uint32_t now) {
            return mouse_press_count(&clicks,now,x,0,500,2,2,dbl);
        };
        check(press(0,0,0xfffffff0)==1 && press(0,1,0xffffffff)==2 &&
              press(0,0,0)==3 && press(0,1,1)==4 && press(0,0,2)==5,"click wrap");
        clicks.count=0;
        check(press(0,1,3)==2 && press(30000,0,4)==1 && press(30000,1,5)==2 &&
              press(30000,0,506)==1,"click timeout and locality");
        termole_vt *vt=nullptr;
        if (termole_vt_create(10,4,&vt)!=TERMOLE_CORE_OK) return 1;
        const char data[]="see [dir/name.txt] now\r\n中a文　B";
        termole_vt_feed(vt,data,sizeof data-1);
        auto word=[&](int row,int col,int mode) {
            termole_vt_drag(vt,row,col,mode);
            char buf[128]; size_t n=0;
            if (termole_vt_selected_text(vt,buf,sizeof buf,&n)!=TERMOLE_CORE_OK) return std::string{};
            return std::string(buf,n);
        };
        check(word(0,7,TERMOLE_DRAG_WORD)=="dir/name.txt","wrapped path");
        check(word(0,7,TERMOLE_DRAG_TOKEN)=="[dir/name.txt]","whitespace token");
        check(word(3,1,TERMOLE_DRAG_WORD)=="中a文","wide tail and ideographic space");
        termole_vt_free(vt);
        if (termole_vt_create(12,5,&vt)!=TERMOLE_CORE_OK) return 1;
        const char quoted[]="  \"a '中文' and b\" end\r\nnext 'open";
        termole_vt_feed(vt,quoted,sizeof quoted-1);
        check(word(0,7,TERMOLE_DRAG_QUOTE)=="中文","inner quote");
        check(word(1,2,TERMOLE_DRAG_QUOTE)=="a '中文' and b","outer quote");
        check(word(0,7,TERMOLE_DRAG_ROW)=="  \"a '中文' and b\" end","wrapped logical row");
        check(word(2,8,TERMOLE_DRAG_QUOTE)=="next 'open","unmatched quote");
        auto drag=[&](int row,int col) {
            termole_vt_drag(vt,row,col,TERMOLE_DRAG_UPDATE);
            char buf[128]; size_t n=0;
            if (termole_vt_selected_text(vt,buf,sizeof buf,&n)!=TERMOLE_CORE_OK) return std::string{};
            return std::string(buf,n);
        };
        check(drag(0,7)=="  \"a '中文' and b\" end\nnext 'open","reverse row drag");
        word(0,7,TERMOLE_DRAG_QUOTE);
        check(drag(2,8)=="中文' and b\" end\nnext 'open","extend quote by word");
        termole_vt_free(vt);
        if (termole_vt_create(24,3,&vt)!=TERMOLE_CORE_OK) return 1;
        const char custom[]="first dir/file\r\n中文　last\r\na。bc🦀de:f";
        termole_vt_feed(vt,custom,sizeof custom-1);
        check(termole_vt_set_word_delimiters(vt,"/")==TERMOLE_CORE_OK,"custom slash");
        check(word(0,6,TERMOLE_DRAG_WORD)=="dir" && drag(1,3)=="dir/file\n中文","forward words");
        check(word(1,3,TERMOLE_DRAG_WORD)=="中文" && drag(0,6)=="dir/file\n中文","reverse words");
        termole_vt_set_word_delimiters(vt,"。🦀");
        check(word(2,2,TERMOLE_DRAG_WORD)=="。","wide delimiter continuation");
        check(word(2,3,TERMOLE_DRAG_WORD)=="bc","Unicode breaks");
        check(word(2,3,TERMOLE_DRAG_TOKEN)=="a。bc🦀de:f","token ignores breaks");
        termole_vt_set_word_delimiters(vt,"");
        check(word(2,3,TERMOLE_DRAG_WORD)=="a。bc🦀de:f" &&
              word(1,3,TERMOLE_DRAG_WORD)=="中文","empty keeps spaces");
        termole_vt_set_word_delimiters(vt,nullptr);
        check(word(2,3,TERMOLE_DRAG_WORD)=="a。bc🦀de","restore default breaks");
        termole_vt_free(vt);
    }
    {
        check(selection_scroll_lines(-1,20,3)==-1 && selection_scroll_lines(-20,20,3)==-1 &&
              selection_scroll_lines(-21,20,3)==-2 && selection_scroll_lines(0,20,3)==0 &&
              selection_scroll_lines(59,20,3)==0 && selection_scroll_lines(60,20,3)==1 &&
              selection_scroll_lines(80,20,3)==2 && selection_scroll_lines(300,20,3)==8 &&
              selection_scroll_lines(-300,20,3)==-8,"drag edge speed and bounds");
        termole_vt *vt=nullptr;
        if (termole_vt_create(10,2,&vt)!=TERMOLE_CORE_OK) return 1;
        const char data[]="aaa\r\nbbb\r\nccc\r\nddd";
        termole_vt_feed(vt,data,sizeof data-1);
        char text[64]; size_t size=0;
        auto selected=[&]() {
            if (termole_vt_selected_text(vt,text,sizeof text,&size)!=TERMOLE_CORE_OK) return std::string{};
            return std::string(text,size);
        };
        termole_vt_drag(vt,0,1,TERMOLE_DRAG_BEGIN);
        check(termole_vt_drag(vt,1,1,TERMOLE_DRAG_SCROLL)==TERMOLE_CORE_INVALID_STATE,"live boundary");
        termole_vt_drag(vt,-8,1,TERMOLE_DRAG_SCROLL);
        check(selected()=="aa\nbbb\ncc","drag above viewport");
        check(termole_vt_drag(vt,-1,1,TERMOLE_DRAG_SCROLL)==TERMOLE_CORE_INVALID_STATE,"history boundary");
        termole_vt_drag(vt,8,2,TERMOLE_DRAG_SCROLL);
        check(selected()=="cc\nddd","reverse across anchor");
        termole_vt_drag(vt,0,1,TERMOLE_DRAG_BLOCK);
        termole_vt_drag(vt,-8,1,TERMOLE_DRAG_SCROLL);
        termole_vt_drag(vt,8,2,TERMOLE_DRAG_SCROLL);
        check(selected()=="cc\ndd","reverse block across anchor");
        termole_vt_drag(vt,0,0,TERMOLE_DRAG_END);
        check(termole_vt_drag(vt,-1,1,TERMOLE_DRAG_SCROLL)==TERMOLE_CORE_INVALID_STATE,"no scroll after release");
        termole_vt_free(vt);
    }
    static_assert(sizeof(termole_cell)==56 && offsetof(termole_cell,foreground)==48);
    {
        termole_vt *vt=nullptr;
        if (termole_vt_create(24,3,&vt)!=TERMOLE_CORE_OK) return 1;
        auto send=[&](std::string_view bytes) {
            for (char c:bytes) check(termole_vt_feed(vt,&c,1)==TERMOLE_CORE_OK,"decoration byte");
        };
        send("\033[4;53;58:2::17:34:51mA\033[4:2;55mB\033[4:3;58:5:2mC\033[4:4mD\033[4:5;59mE\033[24mF\033[8;4;53mG\033[0mH");
        const termole_frame *frame=nullptr;
        if (termole_vt_frame(vt,&frame)!=TERMOLE_CORE_OK) return 1;
        auto cells=frame->cells;
        for (unsigned i=0;i<5;++i) {
            auto a=cells[i].attributes;
            check((a&TERMOLE_CELL_UNDERLINE) && ((a&TERMOLE_CELL_UNDERLINE_KIND)>>9)==i,"five line styles");
            check(bool(a&TERMOLE_CELL_OVERLINE)==(i==0) && !(a&TERMOLE_CELL_FAINT),"overline and colon isolation");
        }
        check(cells[1].underline_red==17 && cells[1].underline_green==34 && cells[1].underline_blue==51,"truecolor underline");
        check((cells[2].attributes&TERMOLE_CELL_UNDERLINE_INDEX) && cells[2].underline_red==2,"palette underline");
        check(cells[4].attributes==(TERMOLE_CELL_UNDERLINE|(4<<9)) && !cells[5].attributes &&
              (cells[6].attributes&TERMOLE_CELL_INVISIBLE) && !cells[7].attributes,"decoration resets and concealment");
        send("\033]4;2;rgb:ff/cc/11\a");
        termole_cell c{};
        termole_vt_cell(vt,0,2,&c);
        check((c.attributes&TERMOLE_CELL_UNDERLINE_RGB) && c.underline_red==255 &&
              c.underline_green==204 && c.underline_blue==17,"OSC recolors existing underline");
        send("\033]104;2\033\\");
        termole_vt_cell(vt,0,2,&c);
        check(c.attributes&TERMOLE_CELL_UNDERLINE_INDEX,"reset restores palette link");
        termole_vt_free(vt);
    }
    {
        Terminal t(20,2);
        feed(t,"\033[5;38;2;120;160;200mA\033[25mB");
        auto s=t.snapshot();
        check((s.cells[0].attributes & kAttrBlink) && !(s.cells[1].attributes & kAttrBlink),"blink reset");
        feed(t,"\r\nplain\r\n\033[5;8;44mhidden\033[0m");
        s=t.snapshot();
        for (auto& cell:s.cells)
            check(!(cell.attributes & kAttrBlink) || (cell.attributes & kAttrHidden),"concealed blink");
        check(t.snapshot(1).cells[0].attributes & kAttrBlink,"blink returns with history");
        feed(t,"\033c\033[9mX\033[29mY");
        s=t.snapshot();
        check(s.cells[0].attributes==kAttrStrike && !s.cells[1].attributes,"RIS and strike reset");
    }
    for (uint32_t limit : {0u,1000u,5000u,9001u}) {
        Terminal t(80,24,limit);
        t.resize(80,3);
        feed(t,"first\r\n");
        for (int i=0;i<1001;++i) feed(t,"row\r\n");
        auto document = [&] { return t.selection_text(0,0,(int)t.scrollback_line_count()+2,79); };
        std::string rows;
        for (int i=0;i<1001;++i) rows += "row\n";
        if (limit) check(document() == "first\n"+rows,"capacity excludes live grid");
        for (int i=1001;i<4000;++i) feed(t,"row\r\n");
        feed(t,"last");
        rows.clear();
        for (unsigned i=0;i<std::min(4000u,limit+2);++i) rows += "row\n";
        check(document() == (limit >= 3999 ? "first\n" : "") + rows + "last","independent history cap");
        check(t.text() == "row\nrow\nlast","history cap preserves live grid");
        t.resize(2,3);
        check(t.scrollback_line_count() <= limit,"reflow respects cap");
        feed(t,"\033c");
        for (unsigned i=0;i<limit+5;++i) feed(t,"a\r\n");
        check(t.scrollback_line_count()==limit,"RIS preserves configured capacity");
    }
    for (bool split : {false,true}) {
        Terminal t(8,2);
        feed(t,"past\r\nfirst\r\nlast");
        auto before = t.snapshot();
        check(t.selection_text(0,0,2,7) == "past\nfirst\nlast","full document before ED3");
        if (split) for (char ch : std::string_view("\033[3J")) feed(t,{&ch,1});
        else feed(t,"\033[3J");
        auto after = t.snapshot();
        check(!t.scrollback_line_count() && t.text()=="first\nlast" &&
              before.cursor_column==after.cursor_column && before.cursor_row==after.cursor_row,
              "ED3 clears only history");
    }
    {
        termole_vt *vt=nullptr;
        if (termole_vt_create_with_history(8,2,2,&vt)!=TERMOLE_CORE_OK) return 1;
        auto send=[&](std::string_view s){termole_vt_feed(vt,s.data(),s.size());};
        send("one\r\ntwo\r\nthree\r\nfour");
        termole_vt_scroll(vt,-2);
        termole_vt_select(vt,1,0,1,2);
        send("\r\nfive");
        char buf[64];
        size_t n=0;
        check(termole_vt_selected_text(vt,buf,sizeof buf,&n)==TERMOLE_CORE_OK &&
              std::string_view(buf,n)=="two","selection follows evicted row");
        send("\r\nsix");
        check(termole_vt_selected_text(vt,buf,sizeof buf,&n)==TERMOLE_CORE_INVALID_STATE,
              "evicted selection clears");
        check(termole_vt_text(vt,buf,sizeof buf,&n)==TERMOLE_CORE_OK &&
              std::string_view(buf,n)=="three\nfour","viewport clamps to oldest retained row");
        send("\033[3J");
        check(termole_vt_text(vt,buf,sizeof buf,&n)==TERMOLE_CORE_OK &&
              std::string_view(buf,n)=="five\nsix","ED3 returns viewport to live rows");
        termole_vt_free(vt);
    }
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
        for (auto change : {"\033[?1049h","\033[?47h\033[?47l","\033[?1047h\033[!p","\033c"}) {
            send("\033cmain");
            check(termole_vt_drag(vt,0,0,TERMOLE_DRAG_BEGIN)==TERMOLE_CORE_OK,"begin primary drag");
            send(change);
            send("\033[Hnext");
            check(termole_vt_drag(vt,0,3,TERMOLE_DRAG_UPDATE)==TERMOLE_CORE_INVALID_STATE &&
                  termole_vt_selected_text(vt,text,sizeof text,&size)==TERMOLE_CORE_INVALID_STATE,
                  "screen transition discards drag even when back on primary");
        }
        send("\033[?1049h\033[Hkeep");
        check(termole_vt_drag(vt,0,0,TERMOLE_DRAG_BEGIN)==TERMOLE_CORE_OK,"begin alternate drag");
        send("\033[?1049h going");
        check(termole_vt_drag(vt,0,3,TERMOLE_DRAG_UPDATE)==TERMOLE_CORE_OK &&
              termole_vt_drag(vt,0,3,TERMOLE_DRAG_END)==TERMOLE_CORE_OK && selected()=="keep",
              "repeated entry keeps alternate drag");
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
        termole_vt_drag(vt,0,0,1);
        termole_vt_drag(vt,65535,65535,0);
        check(selected()=="first\nlast","drag clamps past bottom right");
        termole_vt_drag(vt,0,3,1);
        termole_vt_drag(vt,0,3,0);
        check(selected().empty(),"click does not select");
        termole_vt_drag(vt,-1,-99,0);
        check(selected()=="firs","reverse drag clamps above viewport");
        termole_vt_scroll(vt,-1);
        termole_vt_drag(vt,0,2,0);
        check(selected()=="st\nfirs","drag anchor follows document across scroll");
        termole_vt_drag(vt,0,0,1);
        send("\033[?1049h");
        check(termole_vt_drag(vt,1,1,0)==TERMOLE_CORE_INVALID_STATE,"screen change cancels drag");
        check(termole_vt_select(vt,0,0,0,12) == TERMOLE_CORE_INVALID_ARGUMENT,"reject invalid viewport column");
        termole_vt_free(vt);
    }
    return failures != 0;
}
