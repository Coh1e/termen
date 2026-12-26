#include "gui/bitmap.h"
#include "gui/surface.h"
#include <cmath>
#include <cstring>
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

static int depth_test()
{
    constexpr size_t width=1919,height=1081;
    std::vector<unsigned char> src(1920*height*8+1),expected(1920*height*4+1,0xab),actual=expected;
    for (size_t i=0;i<src.size()-1;++i) src[i+1]=static_cast<unsigned char>(i*17+i/256);
    CHECK(pack_half10(src.data()+1,1920*8,expected.data()+1,1920*4,width,height,0));
    CHECK(expected[1]!=0xab);
    for (size_t y=0;y<height;++y)
        for (size_t k=0;k<4;++k) CHECK(expected[1+4*(y*1920+width)+k]==0xab);
    for (unsigned n:{1u,4u,render_cpus(),UINT32_MAX}) {
        std::fill(actual.begin(),actual.end(),0xab);
        CHECK(pack_half10(src.data()+1,1920*8,actual.data()+1,1920*4,width,height,n));
        CHECK(actual==expected);
    }
    CHECK(!pack_half10(src.data(),7,actual.data(),4,1,1,1));
    CHECK(!pack_half10(src.data(),8,actual.data(),3,1,1,1));
    // Independently decode every binary16 pattern including NaNs and infinities.
    for (unsigned bits=0;bits<=65535;++bits) {
        uint16_t b=static_cast<uint16_t>(bits),p[]={b,b,b,b};
        uint32_t pixel;
        CHECK(pack_half10(p,8,&pixel,4,1,1,0));
        int e=bits>>10;
        double value=bits>0x7c00 ? 0 : bits>=0x3c00 ? 1 :
            std::ldexp((e ? 1024 : 0)+(bits&1023),e ? e-25 : -24);
        unsigned rgb=static_cast<unsigned>(std::round(value*1023));
        unsigned alpha=static_cast<unsigned>(std::round(value*3));
        CHECK(pixel==(rgb|(rgb<<10)|(rgb<<20)|(alpha<<30)));
    }
    uint32_t colors[]={0xff0000,0x00ff00,0x0000ff},packed[3];
    uint16_t linear[12];
    surface_convert(colors,linear,3,1,16,false,0);
    CHECK(pack_half10(linear,24,packed,12,3,1,0));
    CHECK(packed[0]==0xc00003ffu && packed[1]==0xc00ffc00u && packed[2]==0xfff00000u);
    return 0;
}

int main()
{
    CHECK(!depth_test());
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
