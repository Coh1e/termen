#include "core/links.h"
#include <cstdio>
#include <cstdlib>
#include <new>
#include <string>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)

// Only this test executable replaces allocation. Fail once, then allow recovery.
static bool fail_next;
void *operator new(std::size_t n)
{
    if (fail_next) {
        fail_next=false;
        throw std::bad_alloc();
    }
    if (auto *p=std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}
void operator delete(void *p) noexcept { std::free(p); }
void operator delete(void *p,std::size_t) noexcept { std::free(p); }

int main()
{
    termole_vt *vt=nullptr;
    CHECK(!termole_vt_create(80,3,&vt));
    auto feed=[&](std::string_view s) { return termole_vt_feed(vt,s.data(),s.size()); };
    std::string uri="https://example.org/"+std::string(4096,'x')+"a";
    CHECK(!feed("\033]8;;"+uri));
    bool retried=false;
    for (int i=0;i<16384;i++) {
        fail_next=!retried;
        auto rc=feed("y");
        fail_next=false;
        if (rc==TERMOLE_CORE_OUT_OF_MEMORY) {
            CHECK(!retried && !feed("y"));
            retried=true;
        } else CHECK(!rc);
        uri+='y';
    }
    CHECK(retried && !feed("\aA\033]8;;\a"));
    termole_alphabet alphabet{};
    CHECK(termole_parse_alphabet("SA",&alphabet));
    auto *links=termole_links_capture(vt,-1,&alphabet,true);
    CHECK(links && termole_links_count(links)==1);
    size_t first,last;
    CHECK(uri==termole_links_target(links,0,&first,&last));
    termole_links_free(links);
    termole_vt_free(vt);

    CHECK(!termole_vt_create(80,3,&vt));
    std::string lower="abcdefghijklmnopqrstuvwxyz",upper="ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    CHECK(!feed("\033]66;w=1;"+lower+"\a\033]66;w=1;"+lower));
    fail_next=true;
    CHECK(!feed("\a") && fail_next);
    fail_next=false;
    CHECK(!feed("\033]66;w=1;"+upper));
    fail_next=true;
    CHECK(!feed("\a") && !fail_next);
    const termole_frame *frame=nullptr;
    CHECK(!termole_vt_frame(vt,&frame) && frame->cursor_column==2+upper.size());
    char buf[256];
    CHECK(!termole_vt_text(vt,buf,sizeof buf,nullptr) && lower+lower+upper==buf);
    termole_vt_free(vt);

    // Compare single-byte decoding with SIMD runs split around both limits.
    const std::string data(8192,'x');
    const std::string stream =
        "\033]6;" + data + "\aA\033]6;" + data + "\033\\B" +
        "\033]6;" + data + "\030C\033]6;" + data + "\032D" +
        "\033_" + data + "\033\\E\033P$" + data + "\033\\F" +
        "\033]6;" + data + "\xc2\x9c" "G\033]66;w=1;H\a";
    for (size_t chunk : {1u, 11u, 31u, 511u, 512u, 513u, 4095u, 4096u, 4097u, 65536u}) {
        CHECK(!termole_vt_create(80,3,&vt));
        for (size_t pos=0; pos<stream.size(); pos+=chunk)
            CHECK(!feed(std::string_view(stream).substr(pos,chunk)));
        CHECK(!termole_vt_text(vt,buf,sizeof buf,nullptr) && std::string_view(buf)=="ABCDEFGH");
        termole_vt_free(vt);
    }
}
