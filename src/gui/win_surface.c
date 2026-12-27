#define COBJMACROS
#include "gui/win_surface.h"
#include "gui/surface.h"
#include "common/diagnostic.h"
#include <stdlib.h>

void win_surface_close(win_surface *s)
{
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
    IDXGISwapChain_QueryInterface(s->chain,&IID_IDXGISwapChain1,(void **)&s->partial);
    IDXGIFactory *factory=NULL;
    hr=IDXGISwapChain_GetParent(s->chain,&IID_IDXGIFactory,(void **)&factory);
    if (SUCCEEDED(hr)) {
        hr=IDXGIFactory_MakeWindowAssociation(factory,window,DXGI_MWA_NO_ALT_ENTER);
        IDXGIFactory_Release(factory);
    }
    return hr;
}

bool win_surface_draw(win_surface *s,HWND window,const uint32_t *pixels,int width,int height,
                      unsigned depth,uint32_t workers,D3D_DRIVER_TYPE driver)
{
    return win_surface_draw_band(s,window,pixels,width,height,depth,workers,driver,0,height);
}

bool win_surface_draw_band(win_surface *s,HWND window,const uint32_t *pixels,int width,int height,
                           unsigned depth,uint32_t workers,D3D_DRIVER_TYPE driver,int top,int bottom)
{
    if (!window || !pixels || width<=0 || height<=0 || width>16384 || height>16384 ||
        (depth!=8 && depth!=10 && depth!=16) || s->failed) return false;
    DXGI_FORMAT format=depth==16 ? DXGI_FORMAT_R16G16B16A16_FLOAT :
        depth==10 ? DXGI_FORMAT_R10G10B10A2_UNORM : DXGI_FORMAT_B8G8R8A8_UNORM;
    unsigned pitch=(unsigned)width*(depth==16 ? 8 : 4);
    if (s->window!=window || s->depth!=depth) win_surface_close(s);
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
    bool band=s->partial && s->synced && width==s->width && height==s->height &&
        top>=0 && bottom<=height && top<bottom && (top || bottom<height);
    if (!band) { top=0; bottom=height; }
    s->width=width;
    s->height=height;
    ID3D11Texture2D *texture=NULL;
    if (FAILED(IDXGISwapChain_GetBuffer(s->chain,0,&IID_ID3D11Texture2D,(void **)&texture))) goto failed;
    D3D11_BOX box={0,top,0,width,bottom,1};
    pixels+=(size_t)top*width;
    if (depth!=8) surface_convert(pixels,s->upload,width,bottom-top,depth,false,workers);
    ID3D11DeviceContext_UpdateSubresource(s->context,(ID3D11Resource *)texture,0,band ? &box : NULL,
                                         depth==8 ? pixels : s->upload,pitch,0);
    ID3D11Texture2D_Release(texture);
    s->band=(RECT){0,top,width,bottom};
    if (band) {
        DXGI_PRESENT_PARAMETERS params={.DirtyRectsCount=1,.pDirtyRects=&s->band};
        HRESULT status=IDXGISwapChain1_Present1(s->partial,0,0,&params);
        s->synced=status==S_OK;
        if (SUCCEEDED(status)) return true;
        IDXGISwapChain1_Release(s->partial);
        s->partial=NULL;
        s->band=(RECT){0,0,width,height};
    }
    HRESULT status=IDXGISwapChain_Present(s->chain,0,0);
    if (FAILED(status)) goto failed;
    s->synced=status==S_OK;
    return true;
failed:
    win_surface_close(s);
    s->failed=true;
    app_log(APP_WARNING,"termole: cannot present %u-bit surface, using GDI\n",depth);
    return false;
}
