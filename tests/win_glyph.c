#define COBJMACROS
#include "gui/win_surface.h"
#include "gui/gdi_render.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define CHECK(x) do { if (!(x)) {fprintf(stderr,"line %d: %s\n",__LINE__,#x);return 1;} } while (0)

// Only tests read the GPU back. Actual presentation never waits on a staging resource.
static int compare(win_surface *s,const uint32_t *ref)
{
    ID3D11Texture2D *target=NULL,*copy=NULL;
    CHECK(SUCCEEDED(IDXGISwapChain_GetBuffer(s->chain,0,&IID_ID3D11Texture2D,(void **)&target)));
    D3D11_TEXTURE2D_DESC desc;
    ID3D11Texture2D_GetDesc(target,&desc);
    desc.BindFlags=desc.MiscFlags=0;
    desc.Usage=D3D11_USAGE_STAGING;
    desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    CHECK(SUCCEEDED(ID3D11Device_CreateTexture2D(s->device,&desc,NULL,&copy)));
    ID3D11DeviceContext_CopyResource(s->context,(ID3D11Resource *)copy,(ID3D11Resource *)target);
    ID3D11Texture2D_Release(target);
    D3D11_MAPPED_SUBRESOURCE read;
    CHECK(SUCCEEDED(ID3D11DeviceContext_Map(s->context,(ID3D11Resource *)copy,0,D3D11_MAP_READ,0,&read)));
    int errors=0;
    for (int y=0;y<s->height;y++) {
        const uint32_t *row=(const uint32_t *)((const char *)read.pData+(size_t)y*read.RowPitch);
        for (int x=0;x<s->width;x++) if ((row[x]^ref[y*s->width+x])&0xffffff) {
            if (!errors++) fprintf(stderr,"pixel %d,%d actual=%08x expected=%08x\n",x,y,row[x],ref[y*s->width+x]);
        }
    }
    ID3D11DeviceContext_Unmap(s->context,(ID3D11Resource *)copy,0);
    ID3D11Texture2D_Release(copy);
    return errors!=0;
}

// Exercise a known back buffer without a present. A private desktop can
// report DXGI_STATUS_OCCLUDED, so this does not claim visible presentation.
static int offscreen(win_surface *s,draw_list *list,uint32_t *expected)
{
    CHECK(s->partial && win_glyph_render_full(s,list));
    CHECK(!compare(s,expected));
    const size_t capacity=list->capacity;
    const draw_instance gray=list->items[9];
    CHECK(gray.kind==DRAW_GRAY);
    const RECT full={0,0,list->width,list->height};
    for (int step=0;step<14;step++) {
        size_t changed=0,drawn=0;
        RECT damage={0};
        if (step==1) {
            list->items[9].ink^=0xffffff;
            changed=drawn=1;
            damage=(RECT){157,8,173,24};
        } else if (step==2) {
            // The move covers part of the preceding unchanged tile.
            list->items[63].x-=5;
            changed=1;
            drawn=2;
            damage=(RECT){254,68,275,84};
        } else if (step==3) {
            list->count--;
            drawn=1;
            damage=(RECT){254,68,270,84};
        } else if (step==5) {
            CHECK(list->count<list->capacity);
            memmove(list->items+10,list->items+9,(list->count-9)*sizeof(draw_instance));
            list->items[9]=(draw_instance){.x=275,.y=110,.width=4,.height=4,
                                           .paper=0xddeeff,.kind=DRAW_PAPER};
            ++list->count;
            changed=list->count-9;
            drawn=1;
            damage=(RECT){275,110,279,114};
        } else if (step==7) {
            --list->count;
            changed=list->count-9;
            memmove(list->items+9,list->items+10,changed*sizeof(draw_instance));
            damage=(RECT){275,110,279,114};
        } else if (step==9) {
            size_t before=list->count;
            draw_item p={.x=200,.y=120,.width=1,.height=1,.kind=DRAW_PAPER,.paper=0xabcdef};
            while (list->count<=capacity) {
                draw_list_add(list,&p,0);
                CHECK(list->valid);
            }
            changed=list->count;
            drawn=list->count-before;
            damage=(RECT){200,120,201,121};
        } else if (step==10) {
            list->count=0;
            damage=(RECT){4,8,275,121};
        } else if (step==11) {
            // Reuse the existing atlas entry for two separated glyphs.
            list->items[0]=list->items[1]=gray;
            list->items[0].x=14;
            list->items[1].x=220;
            list->items[0].y=list->items[1].y=20;
            list->count=2;
            changed=drawn=2;
            damage=(RECT){14,20,236,36};
        } else if (step==6 || step==8 || step>=12) {
            // Force full redraws after insert/delete to check shifted slots,
            // and independently verify invalidation and loss of sync.
            if (step==12) win_glyph_invalidate(s->glyphs);
            drawn=list->count;
            damage=full;
        }
        uint64_t bytes=s->instance_bytes,allocations=s->instance_allocations;
        uint64_t instances=s->glyph_instances,atlas=s->atlas_bytes;
        s->synced=step!=13;
        CHECK((step==6 || step==8) ? win_glyph_render_full(s,list) : win_glyph_render(s,list));
        printf("offscreen step=%d bytes=%llu instances=%llu rect=%ld,%ld,%ld,%ld\n",step,
               (unsigned long long)(s->instance_bytes-bytes),(unsigned long long)(s->glyph_instances-instances),
               s->band.left,s->band.top,s->band.right,s->band.bottom);
        CHECK(EqualRect(&s->band,&damage));
        CHECK(s->atlas_bytes==atlas && s->instance_bytes-bytes==changed*sizeof(draw_instance));
        CHECK(s->instance_allocations-allocations==(unsigned)(step==9));
        CHECK(s->glyph_instances-instances==drawn);
        draw_list_software(list,expected);
        CHECK(!compare(s,expected));
    }
    return 0;
}

static bool sandbox(void)
{
    const char *lease=getenv("TERMOLE_CHECK_LEASE");
    wchar_t account[256];
    DWORD n=ARRAYSIZE(account);
    return lease && *lease && GetUserNameW(account,&n) && !_wcsicmp(account,L"WDAGUtilityAccount");
}

static int visible_present(win_surface *s,HWND window,draw_list *list,uint32_t *expected)
{
    CHECK(sandbox());
    CHECK(SetWindowPos(window,NULL,48,48,list->width,list->height,SWP_NOACTIVATE|SWP_NOZORDER));
    ShowWindow(window,SW_SHOWNOACTIVATE);
    CHECK(UpdateWindow(window) && IsWindowVisible(window));
    s->synced=false;
    CHECK(win_surface_glyphs(s,window,list,s->driver));
    CHECK(s->synced && s->partial && !compare(s,expected));
    bool fault=false;
#ifdef TERMOLE_RENDER_TRACE
    const char *stage=getenv("TERMOLE_TEST_GPU_FAULT");
    fault=stage && !strcmp(stage,"partial");
#endif
    uint64_t bytes=s->instance_bytes,instances=s->glyph_instances,atlas=s->atlas_bytes;
    list->items[0].ink^=0xffffff;
    draw_list_software(list,expected);
    CHECK(win_surface_glyphs(s,window,list,s->driver));
    CHECK(s->synced && !s->failed && !compare(s,expected));
    CHECK(s->instance_bytes-bytes==sizeof(draw_instance) && s->atlas_bytes==atlas);
    RECT damage={14,20,30,36},full={0,0,list->width,list->height};
    if (fault) {
        CHECK(!s->partial && EqualRect(&s->band,&full));
        CHECK(s->glyph_instances-instances==1+list->count);
    } else {
        CHECK(s->partial && EqualRect(&s->band,&damage));
        CHECK(s->glyph_instances-instances==1);
    }
    printf("visible synced=1 partial_fault=%d rect=%ld,%ld,%ld,%ld\n",fault,
           s->band.left,s->band.top,s->band.right,s->band.bottom);
    return 0;
}

// Compare the real renderer against an independent software paint, not
// against a replay of the same atlas. DirectWrite coverage depends on RGB.
static int native_runs(HWND window)
{
    enum { w=320,h=180 };
    termole_gdi_renderer *r=termole_gdi_create(L"Consolas",16,0);
    termole_gdi_renderer *ref=termole_gdi_create(L"Consolas",16,0);
    termole_vt *vt=NULL;
    CHECK(r && ref && termole_vt_create(20,4,&vt)==TERMOLE_CORE_OK);
    BITMAPINFO info={0};
    info.bmiHeader=(BITMAPINFOHEADER){.biSize=sizeof(BITMAPINFOHEADER),.biWidth=w,
        .biHeight=-h,.biPlanes=1,.biBitCount=32};
    HDC dc=CreateCompatibleDC(NULL);
    uint32_t *pixels=NULL;
    HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,(void **)&pixels,NULL,0);
    CHECK(dc && bitmap && pixels);
    HGDIOBJ old=SelectObject(dc,bitmap);
    CHECK(old);
    const char *frames[]={
        "\033[?25l\033[48;2;40;44;52m\033[38;2;229;192;123mOS  Windows\r\n中文 AgMWil 😀",
        "\033[1;1H\033[38;2;152;195;121mOS",
        "\033[2;1H\033[2K\033[7mBold 123"
    };
    win_surface *s=termole_gdi_surface(r);
    for (unsigned i=0;i<sizeof frames/sizeof *frames;i++) {
        const termole_frame *frame=NULL;
        CHECK(termole_vt_feed(vt,frames[i],strlen(frames[i]))==TERMOLE_CORE_OK);
        CHECK(termole_vt_frame(vt,&frame)==TERMOLE_CORE_OK);
        uint64_t batches=s->glyph_batches;
        termole_gdi_update(r,window,dc,frame,1,w,h);
        CHECK(s->driver==D3D_DRIVER_TYPE_HARDWARE && s->chain && s->glyph_batches>batches);
        termole_gdi_present(ref,NULL,dc,frame,1,w,h);
        GdiFlush();
        CHECK(!compare(s,pixels));
        memset(pixels,0xa5,w*h*sizeof *pixels);
        CHECK(termole_gdi_replay(r,dc,w,h));
        GdiFlush();
        CHECK(!compare(s,pixels));
    }
    SelectObject(dc,old);
    DeleteObject(bitmap);
    DeleteDC(dc);
    termole_vt_free(vt);
    termole_gdi_destroy(ref);
    termole_gdi_destroy(r);
    return 0;
}

int main(int argc,char **argv)
{
    bool visible=argc==3 && !strcmp(argv[2],"visible");
    bool recovery=argc==3 && !strcmp(argv[2],"resize");
    CHECK(argc==2 || visible || recovery);
    if (visible && !sandbox()) return 125;
    D3D_DRIVER_TYPE driver=!strcmp(argv[1],"warp") ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE;
    HWND window=CreateWindowW(L"STATIC",L"Termole glyph probe",WS_POPUP,
                              0,0,320,180,NULL,NULL,GetModuleHandleW(NULL),NULL);
    CHECK(window);
    win_surface surface={0};
    draw_list list;
    CHECK(draw_list_init(&list,128));
    uint32_t mask[16*16],expected[320*180];
    for (unsigned i=0;i<256;i++) mask[i]=i*0x179331u;
    for (int iteration=0;iteration<4;iteration++) {
        if (iteration==3) win_surface_close(&surface);
        draw_list_begin(&list,iteration<2 ? 320 : 288,180,0x123456);
        for (int j=0;j<64;j++) {
            draw_item item={4+(j%16)*17,8+(j/16)*20,16,16,
                (0xfca080u+j*193u)^(iteration*97u),0x204081,j%4,mask,16};
            draw_list_add(&list,&item,0);
        }
        CHECK(list.valid && list.count==64);
        draw_list_software(&list,expected);
        bool lost=recovery && iteration==2;
        if (lost) {
            CHECK(!win_surface_glyphs(&surface,window,&list,driver));
            CHECK(surface.failed && !surface.device && !surface.chain && !surface.glyphs);
            win_surface_close(&surface);
        }
        if (visible) win_glyph_invalidate(surface.glyphs);
        uint64_t prior=surface.atlas_bytes,bytes=surface.instance_bytes;
        uint64_t allocations=surface.instance_allocations;
        CHECK(win_surface_glyphs(&surface,window,&list,driver));
        CHECK(surface.driver==driver && surface.glyph_batches);
        CHECK(surface.atlas_bytes-prior==((!iteration || lost || iteration==3) ? 3072 : 0));
        CHECK(surface.instance_bytes-bytes==list.count*sizeof(draw_instance));
        CHECK(surface.instance_allocations-allocations==(unsigned)(!iteration || lost || iteration==3));
        CHECK(!compare(&surface,expected));
        printf("%s frame=%d atlas_bytes=%llu batches=%llu\n",argv[1],iteration,
               (unsigned long long)(surface.atlas_bytes-prior),(unsigned long long)surface.glyph_batches);
    }
    IDXGIDevice *dxgi=NULL;
    IDXGIAdapter *adapter=NULL;
    DXGI_ADAPTER_DESC desc;
    CHECK(SUCCEEDED(ID3D11Device_QueryInterface(surface.device,&IID_IDXGIDevice,(void **)&dxgi)));
    CHECK(SUCCEEDED(IDXGIDevice_GetAdapter(dxgi,&adapter)));
    CHECK(SUCCEEDED(IDXGIAdapter_GetDesc(adapter,&desc)));
    printf("vendor=%x device=%x adapter=%ls\n",desc.VendorId,desc.DeviceId,desc.Description);
    if (driver==D3D_DRIVER_TYPE_HARDWARE) CHECK(desc.VendorId!=0x1414 || desc.DeviceId!=0x8c);
    IDXGIAdapter_Release(adapter);
    IDXGIDevice_Release(dxgi);
    CHECK(!offscreen(&surface,&list,expected));
    if (visible) CHECK(!visible_present(&surface,window,&list,expected));
    draw_list_destroy(&list);
    win_surface_close(&surface);
    if (driver==D3D_DRIVER_TYPE_HARDWARE && !recovery && !visible) CHECK(!native_runs(window));
    DestroyWindow(window);
    return 0;
}
