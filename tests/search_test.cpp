#include <termole/core.h>
#include "core/search.h"
#include "gui/find.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include "word_boundaries.h"
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); std::abort(); } } while (0)

struct Fixture {
    termole_vt* vt{};
    termole_search_result r{};
    Fixture(int cols, int rows) {
        CHECK(!termole_vt_create_with_history(cols, rows, 2500, &vt));
    }
    ~Fixture() { termole_vt_free(vt); }
    void feed(const std::string& s) { CHECK(!termole_vt_feed(vt, s.data(), s.size())); }
    void find(const std::string& s, int64_t preferred = -1) {
        CHECK(!termole_vt_search(vt, TERMOLE_SEARCH_UPDATE, s.data(), s.size(), preferred, &r));
    }
    void move(termole_search_action action) {
        CHECK(!termole_vt_search(vt, action, nullptr, 0, -1, &r));
    }
    std::string extend(int dir, termole_search_extent extent, size_t capacity = 4096) {
        char data[4096];
        size_t size;
        CHECK(!termole_vt_search_extend(vt, dir, extent, data, capacity, &size, &r));
        return {data, size};
    }
    std::string visible() {
        char data[512];
        size_t size;
        CHECK(!termole_vt_text(vt, data, sizeof(data), &size));
        return {data, size};
    }
    std::string selected() {
        char data[512];
        size_t size;
        CHECK(!termole_vt_selected_text(vt, data, sizeof(data), &size));
        return {data, size};
    }
};

static void extensions() {
    constexpr auto ch = TERMOLE_EXTEND_CHARACTER, word = TERMOLE_EXTEND_WORD;
    constexpr auto token = TERMOLE_EXTEND_TOKEN, line = TERMOLE_EXTEND_LINE;
    Fixture u(20, 3);
    u.feed("xßy\r\nxẞy");
    u.find("ß");
    CHECK(u.r.total == 2 && u.extend(-1, ch, 2).empty());
    CHECK(u.extend(-1, ch, 3) == "xß");
    CHECK(u.extend(1, ch, 4) == "xßy");
    CHECK(u.r.total == 2 && u.selected() == "xẞy");
    Fixture w(20, 2);
    w.feed("one::two  three");
    w.find("two");
    CHECK(w.extend(-1, word) == "::two");
    CHECK(w.extend(1, word) == "::two  three");
    Fixture s(8, 5);
    s.feed("xab\x1b]66;w=2;:\x07" "cd\x1b]66;w=1; \x07" "ef\r\n1234567中Z");
    s.find("x");
    CHECK(s.extend(1, word) == "xab");
    CHECK(s.extend(1, token) == "xab:cd");
    s.find("123456");
    CHECK(s.extend(1, word) == "1234567中Z");
    s.find("Z");
    CHECK(s.extend(-1, word) == "1234567中Z");
    s.feed("\r\nq\x1b]66;w=2;字\x07" "end");
    s.find("q");
    CHECK(s.extend(1, word) == "q字end");
    Fixture b(8, 5);
    b.feed("中\r\nab c\r\n\r\n末");
    b.find("ab");
    CHECK(b.extend(-1, ch) == "中\nab" && b.r.total == 1);
    CHECK(b.extend(1, ch) == "中\nab ");
    b.find("c");
    CHECK(b.extend(1, ch, 2).empty());
    CHECK(b.extend(1, ch) == "c\n\n末" && b.r.total == 1);
    CHECK(b.extend(1, ch).empty());
    Fixture l(8, 3);
    l.feed("one\r\ntwo\r\nend");
    l.find("two");
    CHECK(l.extend(1, line) == "two\nend");
    CHECK(l.extend(-1, line) == "one\ntwo\nend");
    l.find("two\nend");
    CHECK(l.r.total == 1);
    Fixture h(8, 3);
    h.feed("12345中abc:def\r\n12345中abc:def");
    h.find("a");
    h.move(TERMOLE_SEARCH_OLDER);
    CHECK(h.extend(-1, ch) == "中a" && h.r.position == 2);
    CHECK(h.extend(1, word) == "中abc" && h.r.position == 2);
    CHECK(h.extend(1, token, 5).empty());
    CHECK(h.extend(1, token) == "中abc:def");
    h.find("missing");
    CHECK(h.extend(-1, line).empty());
}

static void restoration() {
    Fixture t(12, 3);
    t.feed("1234567890\r\nanchor\r\nrow2\r\nrow3\r\nrow4\r\nlast");
    CHECK(!termole_vt_scroll(t.vt, -2));
    t.find("last");
    CHECK(!termole_vt_resize(t.vt, 6, 3));
    t.move(TERMOLE_SEARCH_RESTORE);
    CHECK(t.visible() == "anchor\nrow2\nrow3");
    t.find("last");
    t.feed("\r\nnext");
    t.find("");
    CHECK(t.visible() == "anchor\nrow2\nrow3");
    for (int i = 0; i < 10000; ++i) t.feed("\r\nnew");
    t.move(TERMOLE_SEARCH_RESTORE);
    CHECK(t.r.scroll_offset == 2500 && t.visible() == "new\nnew\nnew");
    for (auto needle : {"match", "Match"}) {
        Fixture s(16, 2);
        s.feed("Match\r\nmiddle\r\nlast\x1b[?1049h\x1b[HMatch");
        s.find(needle);
        CHECK(s.r.total == 1);
        s.feed("\x1b[?1049l");
        s.move(TERMOLE_SEARCH_REFRESH);
        CHECK(s.r.total == 1 && s.r.scroll_offset == 1);
        s.move(TERMOLE_SEARCH_RESTORE);
        CHECK(!s.r.scroll_offset && s.r.first == -1);
        s.feed("\x1b[?1049h\x1b[HMatch");
        s.move(TERMOLE_SEARCH_NEWER);
        CHECK(s.r.total == 1);
        s.move(TERMOLE_SEARCH_RESTORE);
        CHECK(s.r.first == -1);
    }
    Fixture r(16, 2);
    r.feed("old\r\nmiddle\r\nlast");
    CHECK(!termole_vt_scroll(r.vt, -1));
    r.find("last");
    r.feed("\x1b" "cfirst\r\nsecond\r\nthird");
    CHECK(!termole_vt_select(r.vt, 0, 0, 0, 5));
    r.move(TERMOLE_SEARCH_RESTORE);
    CHECK(r.selected() == "second");
    r.find("first");
    CHECK(r.r.scroll_offset == 1);
    r.move(TERMOLE_SEARCH_RESTORE);
    CHECK(!r.r.scroll_offset);
    Fixture a(12, 2);
    a.feed("first\r\nnext\r\nlast\x1b[?1049h");
    a.find("");
    a.feed("\x1b[?1049l");
    CHECK(!termole_vt_scroll(a.vt, -1));
    CHECK(!termole_vt_select(a.vt, 0, 0, 0, 4));
    a.move(TERMOLE_SEARCH_CANCEL);
    CHECK(a.r.scroll_offset == 1 && a.selected() == "first");
    Fixture b(12, 2);
    b.feed("first\r\nnext\r\nlast");
    b.find("first");
    b.feed("\r\nnew");
    b.move(TERMOLE_SEARCH_CANCEL);
    CHECK(b.visible() == "last\nnew");
}

static void repeat_search() {
    Fixture t(20,3);
    t.feed("find\r\nfind");
    termole_find f{};
    CHECK(find_apply(t.vt,&f,FIND_BEGIN,nullptr,0,-1));
    CHECK(find_apply(t.vt,&f,FIND_INSERT,"find",4,-1));
    CHECK(f.hit.total==2 && f.hit.position==1 && f.hit.first==20);
    CHECK(find_apply(t.vt,&f,FIND_BEGIN,nullptr,0,-1));
    CHECK(f.hit.position==2 && f.hit.first==0 && t.selected()=="find");
    CHECK(find_apply(t.vt,&f,MODE_FIND_NEXT,nullptr,0,-1));
    CHECK(f.hit.position==1 && f.hit.first==20 && t.selected()=="find");
}

static void bottom_scroll() {
    Fixture t(12,2);
    t.feed("1\r\n2\r\n3");
    CHECK(!termole_vt_scroll(t.vt,INT32_MIN));
    CHECK(t.visible()=="1\n2");
    CHECK(!termole_vt_scroll(t.vt,INT32_MAX));
    CHECK(t.visible()=="2\n3");
    termole_document_state before{},after{};
    CHECK(!termole_vt_document_state(t.vt,&before));
    for (int i=0;i<64;++i) CHECK(!termole_vt_scroll(t.vt,INT32_MAX));
    CHECK(!termole_vt_document_state(t.vt,&after));
    CHECK(before.output_serial==after.output_serial && before.generation==after.generation &&
          before.history==after.history && before.evicted==after.evicted && t.visible()=="2\n3");
    t.feed("\r\n4");
    CHECK(t.visible()=="3\n4");
}

static void search_bindings() {
    Fixture t(20,4);
    t.feed("a\r\nb\r\nc\r\nd\r\ne\r\nf\r\ng\r\nh\r\ni\r\nj\r\nk\r\nl");
    termole_find f{};
    termole_shortcuts keys{};
    constexpr unsigned F1=112, left=37, right=39, home=36, end=35, del=46, back=8;
    constexpr unsigned shift=1, alt=2, ctrl=4;
    const uint8_t actions[]={MODE_SCROLLBACK_UP_LINE,MODE_SCROLLBACK_DOWN_LINE,
        MODE_SCROLLBACK_UP_HALF_PAGE,MODE_SCROLLBACK_DOWN_HALF_PAGE,MODE_SCROLLBACK_HOME,MODE_SCROLLBACK_END};
    for (auto action:actions) {
        auto &m=keys.modes;
        m.bindings[m.count]={static_cast<uint16_t>(F1+m.count),0,action};
        ++m.count;
    }
    auto apply=[&](int op,const std::string &s="") {
        CHECK(op>0 && find_apply(t.vt,&f,op,s.data(),s.size(),-1));
    };
    auto press=[&](unsigned key,unsigned mods=0) { apply(find_binding(&keys,key,mods)); };
    auto check=[&](const char *query,size_t cursor) {
        CHECK(f.active && std::string(f.query,f.length)==query && f.cursor==cursor);
    };
    const struct { unsigned key, mods; char first; } scroll[]={
        {F1+5,0,'i'},{F1+1,0,'i'},{33,shift,'e'},{F1,0,'d'},{F1+1,0,'e'},
        {F1+2,0,'c'},{F1+3,0,'e'},{F1+4,0,'a'},{F1,0,'a'},{34,shift,'e'},{F1+5,0,'i'}
    };
    apply(FIND_BEGIN);
    apply(FIND_INSERT,"kl");
    press(left);
    for (auto step:scroll) {
        press(step.key,step.mods);
        CHECK(t.visible().at(0)==step.first);
        check("kl",1);
    }
    press(27);
    t.feed("\033[?1049h");
    apply(FIND_BEGIN);
    apply(FIND_INSERT,"alt");
    for (auto step:scroll) {
        press(step.key,step.mods);
        check("alt",3);
        CHECK(!f.hit.scroll_offset);
    }
    press(27);
    t.feed("\033[?1049l");
    apply(FIND_BEGIN);
    const char *phrase="中e\u0301 🦀z";
    apply(FIND_INSERT,phrase);
    const struct { unsigned key, mods; size_t cursor; const char *query; } edits[]={
        {end,0,12,phrase},{del,0,12,phrase},{left,ctrl,7,phrase},{'B',alt,0,phrase},
        {back,0,0,phrase},{right,0,3,phrase},{'F',ctrl,6,phrase},{'B',ctrl,3,phrase},
        {left,0,0,phrase},{right,ctrl,7,phrase},{'F',alt,12,phrase},{'A',ctrl,0,phrase},
        {del,0,0,"e\u0301 🦀z"},{right,0,3,"e\u0301 🦀z"},{back,0,0," 🦀z"},
        {'E',ctrl,6," 🦀z"},{back,ctrl,1," "},{'U',ctrl,0,""},{del,0,0,""},{back,0,0,""}
    };
    for (auto step:edits) {
        press(step.key,step.mods);
        check(step.query,step.cursor);
    }
    for (bool use_alt:{false,true}) {
        apply(FIND_INSERT,phrase);
        press(home);
        press(use_alt?'D':del,use_alt?alt:ctrl);
        check("🦀z",0);
        press('K',ctrl);
        check("",0);
    }
    press(27);
}

static void live_search() {
    Fixture t(20,2);
    termole_find f{};
    auto op=[&](int action,const std::string& text="") {
        return find_apply(t.vt,&f,action,text.data(),text.size(),-1);
    };
    CHECK(op(FIND_BEGIN) && op(FIND_INSERT,"Foo") && !f.hit.total);
    t.feed("Foo");
    CHECK(op(MODE_EXTEND_CHAR) && f.hit.total==1);
    CHECK(std::string(f.query,f.length)=="Foo");
    const auto revision=f.revision;
    t.feed(" Foo");
    t.feed("!");
    CHECK(f.revision==revision && f.hit.total==1);
    CHECK(op(FIND_REFRESH) && f.revision!=revision && f.hit.total==2);
    CHECK(!op(FIND_REFRESH));
    t.feed("\rbar bar");
    CHECK(op(MODE_COMMIT) && !f.active && f.hit.first<0);
    size_t length=0;
    CHECK(termole_vt_selected_text(t.vt,nullptr,0,&length)==TERMOLE_CORE_INVALID_STATE);
    CHECK(!op(FIND_REFRESH));
    CHECK(op(FIND_BEGIN) && op(FIND_INSERT,"bar") && f.hit.total==2);
    t.feed("\rBAR BAR");
    CHECK(op(MODE_COMMIT) && !f.active && t.selected()=="BAR");
    CHECK(!op(FIND_REFRESH));
}

static void editor() {
    Fixture t(24, 4);
    termole_find f{};
    auto op=[&](int action,const std::string &s="") {
        CHECK(find_apply(t.vt,&f,action,s.data(),s.size(),-1));
        CHECK(f.cursor<=f.length && f.length<=FIND_CAP);
        return std::string(f.query,f.length);
    };
    op(FIND_BEGIN);
    op(FIND_INSERT,"e\u0301 👩🏽‍💻🇨🇳❤️");
    op(MODE_CURSOR_LEFT);
    CHECK(f.cursor==std::string("e\u0301 👩🏽‍💻🇨🇳").size());
    op(MODE_DELETE_PREV);
    CHECK(op(MODE_DELETE_NEXT)=="e\u0301 👩🏽‍💻");
    CHECK(op(MODE_DELETE_PREV_WORD)=="e\u0301 ");
    op(MODE_CURSOR_HOME);
    CHECK(op(MODE_DELETE_NEXT)==" ");
    op(FIND_INSERT,"👩💻");
    op(MODE_CURSOR_LEFT);
    op(FIND_INSERT,"\u200d");
    CHECK(f.cursor==std::string("👩‍💻").size());
    CHECK(op(MODE_DELETE_PREV)==" ");
    op(FIND_INSERT,"🇨x🇳");
    op(MODE_CURSOR_LEFT);
    op(MODE_DELETE_PREV);
    CHECK(f.cursor==std::string("🇨🇳").size());
    CHECK(op(MODE_DELETE_PREV)==" ");
    op(MODE_DELETE_NEXT);
    CHECK(op(FIND_INSERT,"a  \r\n\r\n中\tb")=="a    中 b");
    op(MODE_DELETE_TO_START);
    op(FIND_INSERT,"中文　😍x");
    op(MODE_CURSOR_LEFT_WORD);
    CHECK(f.cursor==9);
    op(MODE_DELETE_NEXT);
    op(FIND_INSERT,"😃");
    op(MODE_CURSOR_LEFT);
    CHECK(op(MODE_DELETE_PREV_WORD)=="😃x");
    op(MODE_CURSOR_RIGHT);
    CHECK(op(MODE_DELETE_TO_END)=="😃");
    op(MODE_DELETE_TO_START);
    CHECK(op(MODE_DELETE_PREV).empty());
    op(FIND_INSERT,std::string(4095,'a'));
    CHECK(op(FIND_INSERT,"中").size()==4095);
    CHECK(op(FIND_INSERT,"\r\n").size()==4096);
    CHECK(op(FIND_INSERT,"x").size()==4096 && f.cursor==4096);
    op(MODE_DELETE_TO_START);
    t.feed("one\r\ntwo\r\nend\r\nOne ab:mid:cd end");
    op(FIND_INSERT,"mid");
    CHECK(op(MODE_EXTEND_BACKWARD_CHAR)==":mid");
    CHECK(op(MODE_EXTEND_CHAR)==":mid:");
    CHECK(op(MODE_EXTEND_BACKWARD_TO_WORD_BOUNDARY)=="ab:mid:");
    CHECK(op(MODE_EXTEND_TO_WORD_BOUNDARY)=="ab:mid:cd");
    CHECK(op(MODE_DELETE_TO_START).empty());
    op(FIND_INSERT,"two");
    op(MODE_EXTEND_LINE_DOWN);
    CHECK(op(MODE_EXTEND_LINE_UP)=="one\ntwo\nend");
    CHECK(op(MODE_DELETE_TO_START).empty());
    op(FIND_INSERT,"clip\nboard");
    op(MODE_CURSOR_HOME);
    op(FIND_INSERT,"选区");
    CHECK(op(FIND_INSERT,"🦀")=="选区🦀clip board");
    op(MODE_CANCEL);
    op(FIND_BEGIN);
    CHECK(op(MODE_FIND_PREV)=="选区🦀clip board");
    op(MODE_DELETE_TO_START);
    op(FIND_INSERT,"One");
    CHECK(f.hit.total==1);
    op(MODE_DELETE_TO_START);
    op(FIND_INSERT,"one");
    CHECK(f.hit.total==2 && f.hit.position==1);
    for (int action : {MODE_FIND_PREV,MODE_FIND_NEXT}) {
        op(action);
        CHECK(f.hit.position==2);
        op(action);
        CHECK(f.hit.position==1);
    }
    op(MODE_COMMIT);
    CHECK(!f.active && t.selected()=="One");
    op(FIND_BEGIN);
    CHECK(op(MODE_FIND_PREV)=="one");
    t.feed("\rxxx");
    op(MODE_COMMIT);
    CHECK(t.selected()=="one");
}

static void configured_words() {
    Fixture t(40,6);
    t.feed(WORD_SAMPLE);
    for (auto test:word_cases) {
        CHECK(!termole_vt_set_word_delimiters(t.vt,test.delimiters));
        for (bool token:{false,true}) {
            const char *want=token ? WORD_TOKEN : test.word;
            CHECK(!termole_vt_drag(t.vt,0,8,token ? TERMOLE_DRAG_TOKEN : TERMOLE_DRAG_WORD));
            CHECK(t.selected()==want);
            termole_find f{};
            CHECK(find_apply(t.vt,&f,FIND_BEGIN,nullptr,0,0));
            CHECK(find_apply(t.vt,&f,FIND_INSERT,"am",2,0));
            CHECK(find_apply(t.vt,&f,token ? MODE_EXTEND_BACKWARD_TO_NEXT_WHITESPACE :
                             MODE_EXTEND_BACKWARD_TO_WORD_BOUNDARY,nullptr,0,0));
            CHECK(find_apply(t.vt,&f,token ? MODE_EXTEND_TO_NEXT_WHITESPACE :
                             MODE_EXTEND_TO_WORD_BOUNDARY,nullptr,0,0));
            CHECK(std::string(f.query,f.length)==want && t.selected()==want);
            CHECK(find_apply(t.vt,&f,MODE_CANCEL,nullptr,0,0));
        }
    }
}

namespace termole {
struct SearchCacheProbe {
    static void verify() {
        Terminal screen(80, 8, 2500);
        for (int row = 0; row < 2000; ++row) {
            for (int x = 0; x < 70; ++x) screen.input(U'X');
            screen.input(U'\r');
            screen.input(U'\n');
        }
        Search search;
        termole_search_result result{};
        auto step = [&](termole_search_action action, int64_t preferred = -1) {
            CHECK(search.run(screen, 1, 0, result.first, action, "X", preferred, result) == TERMOLE_CORE_OK);
            CHECK(result.total == 140000 && search.cache.size() == 65536);
            // Verify every resident slot, including both ends of the circular window.
            for (auto i = search.cached_end - search.cache.size(); i < search.cached_end; ++i) {
                const auto& hit = search.cache[i % search.cache.size()];
                const auto cell = static_cast<int64_t>((i / 70) * 80 + i % 70);
                CHECK(hit.first == cell && hit.last == cell);
            }
        };
        auto contains = [&](uint64_t i) {
            return i >= search.cached_end - search.cache.size() && i < search.cached_end;
        };
        step(TERMOLE_SEARCH_UPDATE);
        CHECK(!contains(1) && contains(139998));
        step(TERMOLE_SEARCH_NEWER);
        CHECK(result.position == 140000);
        step(TERMOLE_SEARCH_NEWER);
        CHECK(result.position == 139999 && contains(1) && !contains(139998));
        step(TERMOLE_SEARCH_OLDER);
        step(TERMOLE_SEARCH_OLDER);
        CHECK(result.position == 1);
        step(TERMOLE_SEARCH_OLDER);
        CHECK(result.position == 2);
        step(TERMOLE_SEARCH_UPDATE, 80030);
        CHECK(result.position == 69970 && contains(70029) && contains(70031));
        step(TERMOLE_SEARCH_OLDER);
        CHECK(result.position == 69971 && result.first == 80029);
        step(TERMOLE_SEARCH_NEWER);
        CHECK(result.position == 69970 && result.first == 80030);
    }
};
}

int search_test(int,char**) {
    termole::SearchCacheProbe::verify();
    configured_words();
    repeat_search();
    bottom_scroll();
    search_bindings();
    editor();
    live_search();
    extensions();
    restoration();
    Fixture u(40, 3);
    u.feed("Été été ÉTÉ Σς σΣ");
    u.find("été");
    CHECK(u.r.total == 3 && u.selected() == "ÉTÉ");
    u.find("Été");
    CHECK(u.r.total == 1);
    u.find("σσ");
    CHECK(u.r.total == 2);
    u.find("");
    CHECK(!u.r.total);
    for (std::string needle : {"foo", "Foo", "été"}) {
        Fixture t(12, 3);
        t.find(needle);
        CHECK(!t.r.total);
        t.feed(needle);
        t.move(TERMOLE_SEARCH_REFRESH);
        CHECK(t.r.total == 1);
        t.feed("\r\n" + needle);
        t.move(TERMOLE_SEARCH_REFRESH);
        CHECK(t.r.total == 2 && t.r.position == 2);
        t.feed("\rxxx\x1b[A\rxxx");
        t.move(TERMOLE_SEARCH_REFRESH);
        CHECK(!t.r.total && t.r.first == -1);
    }
    Fixture d(80, 8);
    for (int i = 0; i < 2000; ++i) d.feed(std::string(70, 'X') + "\r\n");
    d.find("X");
    CHECK(d.r.total == 140000 && d.r.cached == 65536 && d.r.position == 1);
    d.move(TERMOLE_SEARCH_NEWER);
    CHECK(d.r.position == 140000 && d.r.first == 0);
    d.move(TERMOLE_SEARCH_NEWER);
    CHECK(d.r.position == 139999 && d.r.first == 1);
    d.move(TERMOLE_SEARCH_OLDER);
    d.move(TERMOLE_SEARCH_OLDER);
    CHECK(d.r.position == 1);
    d.move(TERMOLE_SEARCH_OLDER);
    CHECK(d.r.position == 2 && d.r.first == 1999 * 80 + 68);
    d.find("X", 80030);
    CHECK(d.r.position == 69970 && d.r.first == 80030);
    d.move(TERMOLE_SEARCH_NEWER);
    CHECK(d.r.first == 80031);
    Fixture t(12, 3);
    t.feed("TargetTarget\r\nTarget");
    t.find("Target");
    CHECK(t.r.total == 3);
    t.move(TERMOLE_SEARCH_OLDER);
    CHECK(t.r.position == 2);
    t.feed("\rhidden");
    t.move(TERMOLE_SEARCH_OLDER);
    CHECK(t.r.total == 2);
    CHECK(!termole_vt_resize(t.vt, 7, 4));
    t.move(TERMOLE_SEARCH_NEWER);
    CHECK(t.r.total == 2 && t.selected() == "Target");
    t.feed("\x1b[?1049h");
    t.move(TERMOLE_SEARCH_OLDER);
    CHECK(!t.r.total);
    t.feed("Target");
    t.move(TERMOLE_SEARCH_OLDER);
    CHECK(t.r.total == 1);
    t.feed("\x1b[?1049l");
    t.move(TERMOLE_SEARCH_OLDER);
    CHECK(t.r.total == 2);
    t.feed("\x1b" "c");
    t.move(TERMOLE_SEARCH_OLDER);
    CHECK(!t.r.total);
    Fixture w(8, 2);
    w.feed("12345中Foo\r\nfoo\r\nFOO\r\nFoo!");
    w.find("foo");
    CHECK(w.r.total == 4);
    w.find("Foo");
    CHECK(w.r.total == 2);
    w.move(TERMOLE_SEARCH_OLDER);
    CHECK(w.r.position == 2 && w.selected() == "Foo");
    CHECK(w.extend(-1, TERMOLE_EXTEND_CHARACTER) == "中Foo");
    w.find("Foo\nfoo");
    CHECK(w.r.total == 1 && w.selected() == "Foo\nfoo");
    w.find("FoO");
    CHECK(!w.r.total && !w.r.scroll_offset);
    w.find("Foo");
    CHECK(w.r.position == 1);
    w.move(TERMOLE_SEARCH_NEWER);
    CHECK(w.r.position == 2);
    w.move(TERMOLE_SEARCH_NEWER);
    CHECK(w.r.position == 1);
    w.move(TERMOLE_SEARCH_CANCEL);
    Fixture h(8, 2);
    h.feed("1234567needle\r\nmore\r\nneedle\r\nlast");
    CHECK(!termole_vt_scroll(h.vt, -1));
    h.find("needle");
    CHECK(h.r.total == 2 && h.r.position == 1);
    h.move(TERMOLE_SEARCH_OLDER);
    CHECK(h.r.position == 2 && h.selected() == "needle");
    h.move(TERMOLE_SEARCH_OLDER);
    CHECK(h.r.position == 1);
    h.move(TERMOLE_SEARCH_NEWER);
    CHECK(h.r.position == 2);
    h.find("missing");
    CHECK(!h.r.total && h.r.scroll_offset == 1);
    size_t length;
    CHECK(termole_vt_selected_text(h.vt, nullptr, 0, &length) == TERMOLE_CORE_INVALID_STATE);
    h.find("");
    h.find("needle");
    h.move(TERMOLE_SEARCH_OLDER);
    h.move(TERMOLE_SEARCH_CANCEL);
    CHECK(h.r.scroll_offset == 1);
    CHECK(termole_vt_search(h.vt, TERMOLE_SEARCH_UPDATE, "\xc3", 1, -1, &h.r)
          == TERMOLE_CORE_INVALID_ARGUMENT);
    return 0;
}
