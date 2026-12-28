#define COBJMACROS
#include "gui/win_surface.h"
#include "gui/gpu_retry.h"
#include "gui/surface.h"
#include "common/diagnostic.h"
#include "common/render_trace.h"
#include <stdlib.h>
#include <math.h>

/* The software frame is premultiplied in sRGB. Convert straight color to
   linear light before premultiplying again for scRGB. */
static uint16_t linear[256][256],opacity[256];
static INIT_ONCE tables=INIT_ONCE_STATIC_INIT;

static uint16_t half_unit(double value)
{
    if (value<=0) return 0;
    int exponent;
    double fraction=frexp(value,&exponent);
    if (exponent < -13) return (uint16_t)(value*16777216+0.5);
    return (uint16_t)(((exponent+13)<<10)+(int)(fraction*2048+0.5));
}

static BOOL CALLBACK build_tables(PINIT_ONCE once,PVOID data,PVOID *context)
{
    (void)once; (void)data; (void)context;
    for (unsigned a=1;a<256;a++) {
        opacity[a]=half_unit(a/255.0);
        for (unsigned c=1;c<256;c++) {
            double s=c<a ? (double)c/a : 1;
            linear[a][c]=half_unit((s<=0.04045 ? s/12.92 : pow((s+0.055)/1.055,2.4))*a/255.0);
        }
    }
    return TRUE;
}

typedef struct {
    const uint32_t *src;
    void *dst;
    unsigned width,depth;
} alpha_job;

static void alpha_rows(void *data,size_t first,size_t end)
{
    const alpha_job *job=data;
    for (size_t i=first*job->width;i<end*job->width;i++) {
        unsigned p=job->src[i],a=p>>24,r=(p>>16)&255,g=(p>>8)&255,b=p&255;
        if (job->depth==16) {
            uint16_t *out=(uint16_t *)job->dst+4*i;
            out[0]=linear[a][r]; out[1]=linear[a][g]; out[2]=linear[a][b]; out[3]=opacity[a];
        } else {
            /* Round alpha to A2 first to keep RGB premultiplied. */
            unsigned alpha=(a+42)/85,scale=alpha*341;
            if (r>a) r=a;
            if (g>a) g=a;
            if (b>a) b=a;
            ((uint32_t *)job->dst)[i]=!alpha ? 0 : (alpha<<30) |
                ((r*scale+a/2)/a) | (((g*scale+a/2)/a)<<10) | (((b*scale+a/2)/a)<<20);
        }
    }
}

void win_surface_close(win_surface *s)
{
#ifdef TERMOLE_GPU_GLYPHS
    win_glyph_close(s->glyphs);
#endif
    if (s->partial) IDXGISwapChain1_Release(s->partial);
    if (s->chain) IDXGISwapChain_Release(s->chain);
    if (s->context) ID3D11DeviceContext_Release(s->context);
    if (s->device) ID3D11Device_Release(s->device);
    free(s->upload);
    *s=(win_surface){0};
}

static HRESULT create_chain(win_surface *s,HWND window,int width,int height,
                            DXGI_FORMAT format,D3D_DRIVER_TYPE driver)
{
    DXGI_SWAP_CHAIN_DESC desc={0};
    desc.BufferDesc.Width=width;
    desc.BufferDesc.Height=height;
    desc.BufferDesc.Format=format;
    desc.SampleDesc.Count=1;
    desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount=1;
    desc.OutputWindow=window;
    desc.Windowed=TRUE;
    /* Blit presentation permits a GDI fallback after a failed resize. */
    desc.SwapEffect=DXGI_SWAP_EFFECT_SEQUENTIAL;
    HRESULT hr=D3D11CreateDeviceAndSwapChain(NULL,driver,NULL,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        NULL,0,D3D11_SDK_VERSION,&desc,&s->chain,&s->device,NULL,&s->context);
    if (FAILED(hr)) return hr;
    s->driver=driver;
#ifdef TERMOLE_RENDER_TRACE
    IDXGIDevice *dxgi=NULL;
    IDXGIAdapter *adapter=NULL;
    DXGI_ADAPTER_DESC info;
    if (SUCCEEDED(ID3D11Device_QueryInterface(s->device,&IID_IDXGIDevice,(void **)&dxgi))) {
        if (SUCCEEDED(IDXGIDevice_GetAdapter(dxgi,&adapter))) {
            if (SUCCEEDED(IDXGIAdapter_GetDesc(adapter,&info))) {
                TRACE_TIME(id);
                TRACE_SPAN("dxgi_adapter",id,id,((uint64_t)info.VendorId<<32)|info.DeviceId);
            }
            IDXGIAdapter_Release(adapter);
        }
        IDXGIDevice_Release(dxgi);
    }
#endif
    IDXGISwapChain_QueryInterface(s->chain,&IID_IDXGISwapChain1,(void **)&s->partial);
    IDXGIFactory *factory=NULL;
    hr=IDXGISwapChain_GetParent(s->chain,&IID_IDXGIFactory,(void **)&factory);
    if (SUCCEEDED(hr)) {
        hr=IDXGIFactory_MakeWindowAssociation(factory,window,DXGI_MWA_NO_ALT_ENTER);
        IDXGIFactory_Release(factory);
    }
    return hr;
}

#ifdef TERMOLE_GPU_GLYPHS
bool win_surface_glyphs(win_surface *s,HWND window,const draw_list *list,D3D_DRIVER_TYPE driver)
{
    if (!window || s->failed || !list || !list->valid || list->width<=0 || list->height<=0 ||
        list->width>16384 || list->height>16384) {
        s->synced=false;
        return false;
    }
    const DXGI_FORMAT format=DXGI_FORMAT_B8G8R8A8_UNORM;
    if (s->window!=window || s->depth!=8 || s->driver!=driver) win_surface_close(s);
    if (!s->chain) {
        if (gpu_fault("create") || FAILED(create_chain(s,window,list->width,list->height,format,driver))) goto failed;
        s->window=window;
        s->depth=8;
    } else if (s->width!=list->width || s->height!=list->height) {
        s->synced=false;
        win_glyph_invalidate(s->glyphs);
        if (gpu_fault("resize") ||
            FAILED(IDXGISwapChain_ResizeBuffers(s->chain,0,list->width,list->height,format,0))) goto failed;
    }
    s->width=list->width;
    s->height=list->height;
    s->argb=false;
    if (!s->glyph_frame) s->synced=false;
    s->glyph_frame=true;
    s->band=(RECT){0,0,s->width,s->height};
    if ((!s->glyphs && gpu_fault("atlas")) || !win_glyph_render(s,list)) goto failed;
    if (IsRectEmpty(&s->band)) return s->synced;
    if (gpu_fault("present")) goto failed;
    // One SEQUENTIAL buffer preserves the pixels outside the dirty rectangle.
    // After occlusion or a backend switch the next submission must be complete.
    if (s->partial && s->synced && (s->band.left || s->band.top ||
            s->band.right!=s->width || s->band.bottom!=s->height)) {
        DXGI_PRESENT_PARAMETERS params={.DirtyRectsCount=1,.pDirtyRects=&s->band};
        TRACE_TIME(partial_start);
        HRESULT partial_status=gpu_fault("partial") ? E_FAIL :
            IDXGISwapChain1_Present1(s->partial,0,0,&params);
        TRACE_SPAN("glyph_present1",partial_start,render_ticks(),(uint32_t)partial_status);
        s->synced=partial_status==S_OK;
        if (SUCCEEDED(partial_status)) return true;
        IDXGISwapChain1_Release(s->partial);
        s->partial=NULL;
        // Never trust the contents left by a rejected partial present.
        if (!win_glyph_render_full(s,list)) goto failed;
    }
    TRACE_TIME(start);
    HRESULT status=IDXGISwapChain_Present(s->chain,0,0);
    TRACE_SPAN("present",start,render_ticks(),(uint32_t)status);
    if (FAILED(status)) goto failed;
    s->synced=status==S_OK;
    return true;
failed:
    win_surface_close(s);
    s->failed=true;
    app_log(APP_WARNING,"termole: glyph presentation failed, using software\n");
    return false;
}
#endif

bool win_surface_draw(win_surface *s,HWND window,const uint32_t *pixels,int width,int height,
                      unsigned depth,uint32_t workers,D3D_DRIVER_TYPE driver)
{
    return win_surface_draw_band(s,window,pixels,width,height,depth,workers,driver,0,height,false);
}

bool win_surface_draw_band(win_surface *s,HWND window,const uint32_t *pixels,int width,int height,
                           unsigned depth,uint32_t workers,D3D_DRIVER_TYPE driver,int top,int bottom,bool argb)
{
    if (!window || !pixels || width<=0 || height<=0 || width>16384 || height>16384 ||
        (depth!=8 && depth!=10 && depth!=16) || s->failed) return false;
    DXGI_FORMAT format=depth==16 ? DXGI_FORMAT_R16G16B16A16_FLOAT :
        depth==10 ? DXGI_FORMAT_R10G10B10A2_UNORM : DXGI_FORMAT_B8G8R8A8_UNORM;
    unsigned pitch=(unsigned)width*(depth==16 ? 8 : 4);
    if (s->window!=window || s->depth!=depth) win_surface_close(s);
#ifdef TERMOLE_GPU_GLYPHS
    if (s->glyph_frame) {
        s->glyph_frame=false;
        s->synced=false;
        win_glyph_invalidate(s->glyphs);
    }
#endif
    if (s->chain && (s->width!=width || s->height!=height) &&
        FAILED(IDXGISwapChain_ResizeBuffers(s->chain,0,width,height,format,0))) {
        /* A retained back buffer prevents ResizeBuffers. Preserve the
           requested precision on a fresh chain before falling back. */
        if (depth==8) goto failed;
        win_surface_close(s);
    }
    if (!s->chain) {
        HRESULT hr=create_chain(s,window,width,height,format,driver);
        if (FAILED(hr) && driver==D3D_DRIVER_TYPE_HARDWARE) {
            win_surface_close(s);
            hr=create_chain(s,window,width,height,format,D3D_DRIVER_TYPE_WARP);
        }
        if (FAILED(hr)) goto failed;
        s->window=window;
        s->depth=depth;
    }
    if (depth!=8 && (s->width!=width || s->height!=height)) {
        free(s->upload);
        s->upload=malloc((size_t)pitch*height);
        if (!s->upload) goto failed;
    }
    /* SEQUENTIAL retains the back buffer. After resize, occlusion or an
       off-screen paint it may no longer match the CPU cache. */
    bool band=s->partial && s->synced && s->argb==argb && width==s->width && height==s->height &&
        top>=0 && bottom<=height && top<bottom && (top || bottom<height);
    if (!band) { top=0; bottom=height; }
    s->argb=argb;
    s->width=width;
    s->height=height;
    ID3D11Texture2D *texture=NULL;
    if (FAILED(IDXGISwapChain_GetBuffer(s->chain,0,&IID_ID3D11Texture2D,(void **)&texture))) goto failed;
    D3D11_BOX box={0,top,0,width,bottom,1};
    const uint32_t *full_pixels=pixels;
    pixels+=(size_t)top*width;
    if (depth!=8 && argb) {
        if (depth==16) InitOnceExecuteOnce(&tables,build_tables,NULL,NULL);
        alpha_job job={pixels,s->upload,width,depth};
        render_rows(alpha_rows,&job,bottom-top,(size_t)width*(bottom-top)/65536,workers);
    } else if (depth!=8) surface_convert(pixels,s->upload,width,bottom-top,depth,false,workers);
    TRACE_TIME(upload_start);
    ID3D11DeviceContext_UpdateSubresource(s->context,(ID3D11Resource *)texture,0,band ? &box : NULL,
                                         depth==8 ? pixels : s->upload,pitch,0);
    TRACE_SPAN("upload",upload_start,render_ticks(),(uint64_t)pitch*(bottom-top));
    ID3D11Texture2D_Release(texture);
    s->band=(RECT){0,top,width,bottom};
    if (band) {
        DXGI_PRESENT_PARAMETERS params={.DirtyRectsCount=1,.pDirtyRects=&s->band};
        TRACE_TIME(partial_start);
        HRESULT status=IDXGISwapChain1_Present1(s->partial,0,0,&params);
        TRACE_SPAN("present1",partial_start,render_ticks(),(uint32_t)status);
        s->synced=status==S_OK;
        if (SUCCEEDED(status)) return true;
        IDXGISwapChain1_Release(s->partial);
        s->partial=NULL;
        // The failed call may have invalidated even pixels outside the band.
        // Disabling partial presentation bounds this retry to one full upload.
        return win_surface_draw_band(s,window,full_pixels,width,height,depth,workers,driver,0,height,argb);
    }
    TRACE_TIME(present_start);
    HRESULT status=IDXGISwapChain_Present(s->chain,0,0);
    TRACE_SPAN("present",present_start,render_ticks(),(uint32_t)status);
    if (FAILED(status)) goto failed;
    s->synced=status==S_OK;
    return true;
failed:
    win_surface_close(s);
    s->failed=true;
    app_log(APP_WARNING,"termole: cannot present %u-bit surface, using GDI\n",depth);
    return false;
}
