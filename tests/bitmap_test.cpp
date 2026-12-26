#include "gui/bitmap.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)

struct Probe {
    std::thread::id caller=std::this_thread::get_id();
    std::atomic<unsigned> active{},peak{},foreign{};
    std::array<std::atomic<unsigned>,128> visits{};
};

static void visit(void *ctx,size_t first,size_t end)
{
    auto& p=*static_cast<Probe*>(ctx);
    unsigned now=++p.active,peak=p.peak;
    while (peak<now && !p.peak.compare_exchange_weak(peak,now)) {}
    if (std::this_thread::get_id()!=p.caller) ++p.foreign;
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    for (size_t y=first;y<end;++y) ++p.visits.at(y);
    --p.active;
}

int main()
{
    for (unsigned workers : {0u,1u,2u,4u,render_cpus(),UINT32_MAX}) {
        Probe p;
        render_rows(visit,&p,p.visits.size(),8,workers);
        unsigned limit=std::max(1u,std::min({workers,render_cpus(),8u}));
        CHECK(p.active==0 && p.peak>=1 && p.peak<=limit);
        CHECK(limit>1 || p.foreign==0);
        for (auto& v:p.visits) CHECK(v==1);
        std::printf("workers=%u peak=%u foreign=%u\n",workers,p.peak.load(),p.foreign.load());
    }
    std::vector<uint32_t> src(513*517);
    for (size_t i=0;i<src.size();++i) {
        unsigned a=(i*19)&255;
        src[i]=(a<<24)|(a<<16)|((a/3)<<8)|(a/2);
    }
    uint32_t tiny[]={0xffff0000,0,0,0xffff0000},out=0;
    CHECK(!bitmap_shrink(FILTER_NONE,tiny,2,2,2,&out,1,1,1,0));
    CHECK(!bitmap_shrink(FILTER_BOX,tiny,2,2,2,&out,3,1,3,0));
    for (int f=0;f<FILTER_COUNT;++f) {
        auto filter=static_cast<bitmap_filter>(f);
        if (filter==FILTER_NONE) continue;
        CHECK(bitmap_shrink(filter,tiny,2,2,2,&out,1,1,1,UINT32_MAX));
        unsigned a=out>>24;
        CHECK(out==a*0x01010000u);
        CHECK((filter==FILTER_NEAREST || filter==FILTER_IMPULSE) ? a==255 : a==127 || a==128);
        std::vector<uint32_t> serial(259*259,0xabcdef01),parallel=serial;
        CHECK(bitmap_shrink(filter,src.data(),513,517,513,serial.data(),257,259,259,0));
        CHECK(bitmap_shrink(filter,src.data(),513,517,513,parallel.data(),257,259,259,4));
        CHECK(serial==parallel);
        for (size_t i=0;i<parallel.size();++i) {
            uint32_t p=parallel[i],alpha=p>>24;
            if (i%259>=257) CHECK(p==0xabcdef01);
            else CHECK((p&255)<=alpha && ((p>>8)&255)<=alpha && ((p>>16)&255)==alpha);
        }
    }
    return 0;
}
