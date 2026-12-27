#pragma once
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <stdint.h>
#include <stdbool.h>

typedef struct {
    IDXGISwapChain *chain;
    IDXGISwapChain1 *partial;
    RECT band;
    bool synced;
    bool argb;
    ID3D11Device *device;
    ID3D11DeviceContext *context;
    HWND window;
    int width,height;
    unsigned depth;
    D3D_DRIVER_TYPE driver;
    void *upload;
    bool failed;
} win_surface;

struct termole_gdi_renderer;
/* Borrowed, owned by the renderer. */
win_surface *termole_gdi_surface(struct termole_gdi_renderer *renderer);
void win_surface_close(win_surface *s);
bool win_surface_draw_band(win_surface *s,HWND window,const uint32_t *pixels,int width,int height,
                           unsigned depth,uint32_t workers,D3D_DRIVER_TYPE driver,int top,int bottom,bool argb);
bool win_surface_draw(win_surface *s,HWND window,const uint32_t *pixels,int width,int height,
                      unsigned depth,uint32_t workers,D3D_DRIVER_TYPE driver);
