// PrintWindow must run on the caller's private desktop, at physical DPI.
#define _WIN32_WINNT 0x0A00
#define NOMINMAX
#include <windows.h>
#include <gdiplus.h>
#include <algorithm>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>

namespace {
struct Chart {
    DWORD pid;
    HWND window{};
    long long area{};
};

BOOL CALLBACK largest(HWND hwnd, LPARAM data)
{
    auto &chart=*reinterpret_cast<Chart*>(data);
    DWORD pid{};
    RECT r{};
    GetWindowThreadProcessId(hwnd,&pid);
    if (pid==chart.pid && IsWindowVisible(hwnd) && GetClientRect(hwnd,&r) &&
        r.right>=320 && r.bottom>=240 && 1LL*r.right*r.bottom>chart.area) {
        chart.window=hwnd;
        chart.area=1LL*r.right*r.bottom;
    }
    return TRUE;
}

void analyze(const std::vector<unsigned> &pixels,int width,int top,int bottom)
{
    std::unordered_map<unsigned,int> counts;
    unsigned background=0;
    int best=0;
    for (auto rgb:pixels) {
        int count=++counts[rgb];
        if (count>best) { best=count; background=rgb; }
    }
    int ink=0,strong=0,bandInk=0,bandStrong=0;
    for (size_t i=0;i<pixels.size();++i) {
        int diff=0;
        for (int shift:{0,8,16})
            diff=std::max(diff,std::abs(int((pixels[i]>>shift)&255)-int((background>>shift)&255)));
        int y=int(i/width);
        bool band=y>=top && y<=bottom;
        if (diff>=24) { ++ink; bandInk+=band; }
        if (diff>=96) { ++strong; bandStrong+=band; }
    }
    printf("colors=%zu\nbackground=#%06x\ninkPixels=%d\ninkRatio=%.6f\n"
           "bandTop=%d\nbandBottom=%d\nbandInkPixels=%d\nstrongPixels=%d\nbandStrongPixels=%d\n",
           counts.size(),background,ink,double(ink)/pixels.size(),top,bottom,bandInk,strong,bandStrong);
}

int capture(wchar_t **args,bool chart)
{
    HWND hwnd{};
    RECT r{};
    int width=0,height=0;
    UINT flags=PW_RENDERFULLCONTENT;
    if (chart) {
        Chart owner{wcstoul(args[2],nullptr,10)};
        EnumWindows(largest,reinterpret_cast<LPARAM>(&owner));
        hwnd=owner.window;
        if (!hwnd) return 2;
        flags|=PW_CLIENTONLY;
        // The DXGI parent can return a blank surface. Ask the view to repaint.
        if (!wcscmp(args[1],L"current")) {
            hwnd=FindWindowExW(hwnd,nullptr,L"TermenViewWindow",nullptr);
            DWORD pid{};
            if (!hwnd || !GetWindowThreadProcessId(hwnd,&pid) || pid!=owner.pid) return 2;
            flags=PW_CLIENTONLY;
        }
        if (!GetClientRect(hwnd,&r)) return 1;
    } else {
        hwnd=reinterpret_cast<HWND>(wcstoull(args[2],nullptr,0));
        if (!IsWindow(hwnd) || !GetWindowRect(hwnd,&r)) return 1;
        width=_wtoi(args[4]);
        height=_wtoi(args[5]);
    }
    if (width<=0) width=r.right-r.left;
    if (height<=0) height=r.bottom-r.top;
    if (width<=0 || height<=0 || 1LL*width*height>64000000) return 1;
    std::vector<unsigned> pixels(size_t(width)*height);
    Gdiplus::Bitmap image(width,height,width*4,PixelFormat32bppRGB,
                          reinterpret_cast<BYTE*>(pixels.data()));
    for (int attempt=0;attempt<3;++attempt) {
        {
            Gdiplus::Graphics graphics(&image);
            HDC dc=graphics.GetHDC();
            if (!dc) return 1;
            BOOL ok=PrintWindow(hwnd,dc,attempt==2 ? 0 : flags);
            graphics.ReleaseHDC(dc);
            if (!ok) return 1;
        }
        if (chart) break;
        for (auto &pixel:pixels) pixel&=0xffffff;
        if (std::any_of(pixels.begin(),pixels.end(),[](unsigned x){return x!=0;})) break;
        Sleep(25);
    }
    // Windows GDI+ PNG encoder.
    constexpr CLSID png{0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
    if (image.Save(args[3],&png,nullptr)!=Gdiplus::Ok) return 1;
    if (chart) printf("%u\n",GetDpiForWindow(hwnd));
    else {
        int top=_wtoi(args[6]),bottom=_wtoi(args[7]);
        if (top<0 || bottom<0) top=bottom=-1;
        else {
            top=std::min(top,height-1);
            bottom=std::clamp(bottom,top,height-1);
        }
        printf("captured=1\nwidth=%d\nheight=%d\n",width,height);
        analyze(pixels,width,top,bottom);
    }
    return 0;
}
}

int wmain(int argc,wchar_t **argv)
{
    if (argc!=4 && argc!=8 && argc!=9) return 1;
    if (!SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) return 1;
    if (argc==9 && !_wfreopen(argv[8],L"w",stdout)) return 1;
    ULONG_PTR token{};
    Gdiplus::GdiplusStartupInput input;
    if (Gdiplus::GdiplusStartup(&token,&input,nullptr)!=Gdiplus::Ok) return 1;
    int status=capture(argv,argc==4);
    Gdiplus::GdiplusShutdown(token);
    return status;
}
