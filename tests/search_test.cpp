#include <termole/core.h>
#include <cstdio>
#include <cstdlib>
#include <string>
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
    std::string selected() {
        char data[512];
        size_t size;
        CHECK(!termole_vt_selected_text(vt, data, sizeof(data), &size));
        return {data, size};
    }
};

int main() {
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
    w.find("Foo\nfoo");
    CHECK(w.r.total == 1 && w.selected() == "Foo\nfoo");
    w.find("FoO");
    CHECK(!w.r.total && !w.r.scroll_offset);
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
}
