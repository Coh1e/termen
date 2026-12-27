#define COBJMACROS
#include "gui/win_surface.h"
#include "gui/gdi_render.h"
#include <stdio.h>
#include <string.h>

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

int main(int argc,char **argv)
{
    CHECK(argc==2 || (argc==3 && !strcmp(argv[2],"resize")));
    bool recovery=argc==3;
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
        uint64_t prior=surface.atlas_bytes;
        CHECK(win_surface_glyphs(&surface,window,&list,driver));
        CHECK(surface.driver==driver && surface.glyph_batches);
        CHECK(surface.atlas_bytes-prior==((!iteration || lost || iteration==3) ? 3072 : 0));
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
    draw_list_destroy(&list);
    win_surface_close(&surface);
    DestroyWindow(window);
    return 0;
}
