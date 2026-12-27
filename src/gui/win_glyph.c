#define COBJMACROS
#include "gui/win_surface.h"
#include "common/render_trace.h"
#include "common/diagnostic.h"
#include <d3dcompiler.h>
#include <stdlib.h>
#include <string.h>

typedef struct win_glyph {
    ID3D11VertexShader *vs;
    ID3D11PixelShader *ps;
    ID3D11InputLayout *layout;
    ID3D11Texture2D *atlas;
    ID3D11ShaderResourceView *view;
    ID3D11Buffer *instances,*size;
    unsigned epoch,uploaded,side;
    size_t capacity;
    const draw_list *source;
} win_glyph;

static const char shader[]=
    "cbuffer Grid : register(b0) {float2 scale;};"
    "Texture2D<uint> atlas : register(t0);"
    "struct Vertex {float4 pos:SV_POSITION; nointerpolation uint2 origin:TEXCOORD0;"
    "nointerpolation uint4 tile:TEXCOORD1; nointerpolation uint kind:TEXCOORD2;};"
    "Vertex vs(uint id:SV_VertexID,uint4 rect:RECT,uint4 tile:TILE,uint kind:KIND){"
    "  Vertex v; uint2 p=rect.xy+uint2(id&1,id>>1)*rect.zw;"
    "  v.pos=float4(float2(p)*scale+float2(-1,1),0,1);"
    "  v.origin=rect.xy; v.tile=tile; v.kind=kind; return v; }"
    "uint3 rgb(uint p){return uint3(p>>16,p>>8,p)&255;}"
    "float4 ps(Vertex v):SV_TARGET {"
    "  uint3 color=rgb(v.tile.w);"
    "  if(v.kind!=0){"
    "    uint2 uv=v.tile.xy+uint2(v.pos.xy)-v.origin;"
    "    uint p=atlas.Load(int3(uv,0));"
    "    uint3 a=v.kind==1 ? (p&255).xxx : rgb(p);"
    "    color=v.kind==3 ? rgb(p) : (color*(255-a)+rgb(v.tile.z)*a+127)/255;"
    "  } return float4(float3(color)/255.0,1); }";

void win_glyph_close(win_glyph *g)
{
    if (!g) return;
    if (g->size) ID3D11Buffer_Release(g->size);
    if (g->instances) ID3D11Buffer_Release(g->instances);
    if (g->view) ID3D11ShaderResourceView_Release(g->view);
    if (g->atlas) ID3D11Texture2D_Release(g->atlas);
    if (g->layout) ID3D11InputLayout_Release(g->layout);
    if (g->vs) ID3D11VertexShader_Release(g->vs);
    if (g->ps) ID3D11PixelShader_Release(g->ps);
    free(g);
}

static ID3DBlob *compile(const char *entry,const char *profile)
{
    ID3DBlob *code=NULL,*errors=NULL;
    HRESULT hr=D3DCompile(shader,sizeof shader-1,NULL,NULL,NULL,entry,profile,
                          D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&errors);
    if (errors) {
        app_log(APP_WARNING,"termole: D3D11 %s: %s\n",entry,(char *)ID3D10Blob_GetBufferPointer(errors));
        ID3D10Blob_Release(errors);
    }
    return SUCCEEDED(hr) ? code : NULL;
}

static bool initialize(ID3D11Device *device,win_glyph *g,unsigned side)
{
    ID3DBlob *code=compile("vs","vs_4_0");
    if (!code) return false;
    const D3D11_INPUT_ELEMENT_DESC inputs[]={
        {"RECT",0,DXGI_FORMAT_R32G32B32A32_UINT,0,0,D3D11_INPUT_PER_INSTANCE_DATA,1},
        {"TILE",0,DXGI_FORMAT_R32G32B32A32_UINT,0,16,D3D11_INPUT_PER_INSTANCE_DATA,1},
        {"KIND",0,DXGI_FORMAT_R32_UINT,0,32,D3D11_INPUT_PER_INSTANCE_DATA,1}};
    void *bytes=ID3D10Blob_GetBufferPointer(code);
    SIZE_T length=ID3D10Blob_GetBufferSize(code);
    HRESULT hr=ID3D11Device_CreateVertexShader(device,bytes,length,NULL,&g->vs);
    if (SUCCEEDED(hr)) hr=ID3D11Device_CreateInputLayout(device,inputs,3,bytes,length,&g->layout);
    ID3D10Blob_Release(code);
    if (FAILED(hr)) return false;
    code=compile("ps","ps_4_0");
    if (!code) return false;
    hr=ID3D11Device_CreatePixelShader(device,ID3D10Blob_GetBufferPointer(code),
                                     ID3D10Blob_GetBufferSize(code),NULL,&g->ps);
    ID3D10Blob_Release(code);
    if (FAILED(hr)) return false;
    D3D11_BUFFER_DESC constant={.ByteWidth=16,.BindFlags=D3D11_BIND_CONSTANT_BUFFER};
    if (FAILED(ID3D11Device_CreateBuffer(device,&constant,NULL,&g->size))) return false;
    D3D11_TEXTURE2D_DESC texture={.Width=side,.Height=side,.MipLevels=1,.ArraySize=1,
        .Format=DXGI_FORMAT_R32_UINT,.SampleDesc={1,0},.BindFlags=D3D11_BIND_SHADER_RESOURCE};
    g->side=side;
    return SUCCEEDED(ID3D11Device_CreateTexture2D(device,&texture,NULL,&g->atlas)) &&
        SUCCEEDED(ID3D11Device_CreateShaderResourceView(device,(ID3D11Resource *)g->atlas,NULL,&g->view));
}

bool win_glyph_render(win_surface *s,const draw_list *list)
{
    ID3D11DeviceContext *ctx=s->context;
    if (s->glyphs && s->glyphs->side!=list->side) {
        win_glyph_close(s->glyphs);
        s->glyphs=NULL;
    }
    if (!s->glyphs) {
        s->glyphs=calloc(1,sizeof(win_glyph));
        if (!s->glyphs || !initialize(s->device,s->glyphs,list->side)) return false;
    }
    win_glyph *g=s->glyphs;
    if (g->source!=list || g->epoch!=list->epoch) {
        g->source=list;
        g->epoch=list->epoch;
        g->uploaded=0;
    }
    if (list->count>g->capacity) {
        if (g->instances) ID3D11Buffer_Release(g->instances);
        g->instances=NULL;
        D3D11_BUFFER_DESC desc={.ByteWidth=(UINT)(list->capacity*sizeof(draw_instance)),
            .Usage=D3D11_USAGE_DYNAMIC,.BindFlags=D3D11_BIND_VERTEX_BUFFER,.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE};
        if (FAILED(ID3D11Device_CreateBuffer(s->device,&desc,NULL,&g->instances))) return false;
        g->capacity=list->capacity;
    }
    TRACE_TIME(start);
    uint64_t bytes=0;
    for (;g->uploaded<list->used;++g->uploaded) {
        const draw_tile *t=list->tiles+g->uploaded;
        D3D11_BOX box={t->u,t->v,0,t->u+t->width,t->v+t->height,1};
        ID3D11DeviceContext_UpdateSubresource(ctx,(ID3D11Resource *)g->atlas,0,&box,
            list->pixels+(size_t)t->v*list->side+t->u,list->side*4,0);
        bytes+=(uint64_t)t->width*t->height*4;
    }
    s->atlas_bytes+=bytes;
    if (list->count) {
        D3D11_MAPPED_SUBRESOURCE mapped;
        if (FAILED(ID3D11DeviceContext_Map(ctx,(ID3D11Resource *)g->instances,0,
                                          D3D11_MAP_WRITE_DISCARD,0,&mapped))) return false;
        memcpy(mapped.pData,list->items,list->count*sizeof(draw_instance));
        ID3D11DeviceContext_Unmap(ctx,(ID3D11Resource *)g->instances,0);
    }
    TRACE_TIME(submit);
    TRACE_SPAN("atlas",start,submit,bytes);
    ID3D11Texture2D *back=NULL;
    ID3D11RenderTargetView *target=NULL;
    if (FAILED(IDXGISwapChain_GetBuffer(s->chain,0,&IID_ID3D11Texture2D,(void **)&back))) return false;
    HRESULT hr=ID3D11Device_CreateRenderTargetView(s->device,(ID3D11Resource *)back,NULL,&target);
    ID3D11Texture2D_Release(back);
    if (FAILED(hr)) return false;
    float scale[4]={2.f/list->width,-2.f/list->height};
    float clear[4]={((list->canvas>>16)&255)/255.f,((list->canvas>>8)&255)/255.f,
                    (list->canvas&255)/255.f,1.f};
    D3D11_VIEWPORT viewport={0,0,(float)list->width,(float)list->height,0,1};
    UINT stride=sizeof(draw_instance),offset=0;
    ID3D11DeviceContext_UpdateSubresource(ctx,(ID3D11Resource *)g->size,0,NULL,scale,0,0);
    ID3D11DeviceContext_OMSetRenderTargets(ctx,1,&target,NULL);
    ID3D11DeviceContext_ClearRenderTargetView(ctx,target,clear);
    ID3D11DeviceContext_RSSetViewports(ctx,1,&viewport);
    ID3D11DeviceContext_IASetPrimitiveTopology(ctx,D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ID3D11DeviceContext_IASetInputLayout(ctx,g->layout);
    ID3D11DeviceContext_IASetVertexBuffers(ctx,0,1,&g->instances,&stride,&offset);
    ID3D11DeviceContext_VSSetConstantBuffers(ctx,0,1,&g->size);
    ID3D11DeviceContext_VSSetShader(ctx,g->vs,NULL,0);
    ID3D11DeviceContext_PSSetShader(ctx,g->ps,NULL,0);
    ID3D11DeviceContext_PSSetShaderResources(ctx,0,1,&g->view);
    if (list->count) {
        ID3D11DeviceContext_DrawInstanced(ctx,4,(UINT)list->count,0,0);
        ++s->glyph_batches;
    }
    ID3D11ShaderResourceView *empty=NULL;
    ID3D11DeviceContext_PSSetShaderResources(ctx,0,1,&empty);
    ID3D11DeviceContext_OMSetRenderTargets(ctx,0,NULL,NULL);
    ID3D11RenderTargetView_Release(target);
    TRACE_SPAN("draw",submit,render_ticks(),list->count);
    return true;
}
