#define COBJMACROS
#include "gui/win_surface.h"
#include "common/render_trace.h"
#include "common/diagnostic.h"
#include <d3dcompiler.h>
#include <stdlib.h>
#include <string.h>

#ifdef TERMOLE_RENDER_TRACE
typedef struct {
    ID3D11Query *clock,*start,*end;
    uint64_t submitted;
} gpu_timer;
#endif

typedef struct win_glyph {
    ID3D11VertexShader *vs,*clear_vs;
    ID3D11RasterizerState *scissor;
    ID3D11PixelShader *ps;
    ID3D11InputLayout *layout;
    ID3D11Texture2D *atlas;
    ID3D11ShaderResourceView *view;
    ID3D11Buffer *instances,*size;
    unsigned epoch,uploaded,side;
    size_t capacity,count;
    draw_instance *previous;
    int width,height;
    uint32_t canvas;
    bool retained;
    const draw_list *source;
#ifdef TERMOLE_RENDER_TRACE
    gpu_timer timers[4];
    unsigned next;
#endif
} win_glyph;

static const char shader[]=
    "cbuffer Grid : register(b0) {float2 scale;uint canvas;};"
    "Texture2D<uint> atlas : register(t0);"
    "struct Vertex {float4 pos:SV_POSITION; nointerpolation uint2 origin:TEXCOORD0;"
    "nointerpolation uint4 tile:TEXCOORD1; nointerpolation uint kind:TEXCOORD2;};"
    "Vertex vs(uint id:SV_VertexID,uint4 rect:RECT,uint4 tile:TILE,uint kind:KIND){"
    "  Vertex v; uint2 p=rect.xy+uint2(id&1,id>>1)*rect.zw;"
    "  v.pos=float4(float2(p)*scale+float2(-1,1),0,1);"
    "  v.origin=rect.xy; v.tile=tile; v.kind=kind; return v; }"
    "Vertex clear_vs(uint id:SV_VertexID){"
    "  Vertex v;v.pos=float4(float2(id&1,id>>1)*float2(2,-2)+float2(-1,1),0,1);"
    "  v.origin=uint2(0,0);v.tile=uint4(0,0,0,canvas);v.kind=0;return v;}"
    "uint3 rgb(uint p){return uint3(p>>16,p>>8,p)&255;}"
    "float4 ps(Vertex v):SV_TARGET {"
    "  uint3 color=rgb(v.tile.w);"
    "  if(v.kind!=0){"
    "    uint2 uv=v.tile.xy+uint2(v.pos.xy)-v.origin;"
    "    uint p=atlas.Load(int3(uv,0));"
    "    uint3 a=v.kind==1 ? (p&255).xxx : rgb(p);"
    "    color=v.kind==3 ? rgb(p) : (color*(255-a)+rgb(v.tile.z)*a+127)/255;"
    "  } return float4(float3(color)/255.0,1); }";

void win_glyph_invalidate(win_glyph *g)
{
    if (g) g->retained=false;
}

void win_glyph_close(win_glyph *g)
{
    if (!g) return;
#ifdef TERMOLE_RENDER_TRACE
    for (unsigned i=0;i<4;i++) {
        gpu_timer *t=&g->timers[i];
        if (t->clock) ID3D11Query_Release(t->clock);
        if (t->start) ID3D11Query_Release(t->start);
        if (t->end) ID3D11Query_Release(t->end);
    }
#endif
    if (g->scissor) ID3D11RasterizerState_Release(g->scissor);
    if (g->clear_vs) ID3D11VertexShader_Release(g->clear_vs);
    if (g->size) ID3D11Buffer_Release(g->size);
    if (g->instances) ID3D11Buffer_Release(g->instances);
    if (g->view) ID3D11ShaderResourceView_Release(g->view);
    if (g->atlas) ID3D11Texture2D_Release(g->atlas);
    if (g->layout) ID3D11InputLayout_Release(g->layout);
    if (g->vs) ID3D11VertexShader_Release(g->vs);
    if (g->ps) ID3D11PixelShader_Release(g->ps);
    free(g->previous);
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
    code=compile("clear_vs","vs_4_0");
    if (!code) return false;
    hr=ID3D11Device_CreateVertexShader(device,ID3D10Blob_GetBufferPointer(code),
                                      ID3D10Blob_GetBufferSize(code),NULL,&g->clear_vs);
    ID3D10Blob_Release(code);
    if (FAILED(hr)) return false;
    D3D11_RASTERIZER_DESC raster={.FillMode=D3D11_FILL_SOLID,.CullMode=D3D11_CULL_NONE,
        .DepthClipEnable=TRUE,.ScissorEnable=TRUE};
    if (FAILED(ID3D11Device_CreateRasterizerState(device,&raster,&g->scissor))) return false;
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

#ifdef TERMOLE_RENDER_TRACE
static bool create_query(ID3D11Device *device,D3D11_QUERY type,ID3D11Query **query)
{
    D3D11_QUERY_DESC desc={.Query=type};
    return SUCCEEDED(ID3D11Device_CreateQuery(device,&desc,query));
}

static gpu_timer *begin_timer(win_surface *s,uint64_t submitted)
{
    win_glyph *g=s->glyphs;
    if (g->next>=4) return NULL;
    gpu_timer *t=&g->timers[g->next];
    ID3D11DeviceContext *ctx=s->context;
    if (!t->clock) {
        if (!create_query(s->device,D3D11_QUERY_TIMESTAMP_DISJOINT,&t->clock) ||
            !create_query(s->device,D3D11_QUERY_TIMESTAMP,&t->start) ||
            !create_query(s->device,D3D11_QUERY_TIMESTAMP,&t->end)) {
            g->next=4; // A driver without timestamp support can still render.
            return NULL;
        }
    } else {
        // Read the oldest completed interval only. Never flush or spin on
        // the immediate context, even for the last samples at shutdown.
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT info;
        UINT64 a,b;
        UINT flags=D3D11_ASYNC_GETDATA_DONOTFLUSH;
        if (ID3D11DeviceContext_GetData(ctx,(ID3D11Asynchronous *)t->clock,&info,sizeof info,flags)!=S_OK ||
            ID3D11DeviceContext_GetData(ctx,(ID3D11Asynchronous *)t->start,&a,sizeof a,flags)!=S_OK ||
            ID3D11DeviceContext_GetData(ctx,(ID3D11Asynchronous *)t->end,&b,sizeof b,flags)!=S_OK) return NULL;
        if (!info.Disjoint && info.Frequency && b>=a) {
            uint64_t ns=(uint64_t)((double)(b-a)*1e9/info.Frequency);
            // Join to the original draw by start_100ns, not the later revision.
            TRACE_SPAN("d3d_gpu_ns",t->submitted,t->submitted,ns);
        }
    }
    t->submitted=submitted;
    g->next=(g->next+1)%4;
    ID3D11DeviceContext_Begin(ctx,(ID3D11Asynchronous *)t->clock);
    ID3D11DeviceContext_End(ctx,(ID3D11Asynchronous *)t->start);
    return t;
}
#endif

static void extend_rect(RECT *r,const draw_instance *items,size_t first,size_t end)
{
    for (size_t i=first;i<end;i++) {
        LONG x=items[i].x,y=items[i].y;
        LONG right=x+items[i].width,bottom=y+items[i].height;
        if (x<r->left) r->left=x;
        if (y<r->top) r->top=y;
        if (right>r->right) r->right=right;
        if (bottom>r->bottom) r->bottom=bottom;
    }
}

static bool overlaps(const draw_instance *item,const RECT *r)
{
    return item->x<(UINT)r->right && item->x+item->width>(UINT)r->left &&
           item->y<(UINT)r->bottom && item->y+item->height>(UINT)r->top;
}

static bool render(win_surface *s,const draw_list *list,bool full)
{
    ID3D11DeviceContext *ctx=s->context;
    if (!list || !list->valid) {
        win_glyph_invalidate(s->glyphs);
        return false;
    }
    if (s->glyphs && s->glyphs->side!=list->side) {
        win_glyph_close(s->glyphs);
        s->glyphs=NULL;
    }
    if (!s->glyphs) {
        s->glyphs=calloc(1,sizeof(win_glyph));
        if (!s->glyphs || !initialize(s->device,s->glyphs,list->side)) {
            win_glyph_close(s->glyphs);
            s->glyphs=NULL;
            return false;
        }
    }
    win_glyph *g=s->glyphs;
    size_t first=0,a=g->count,b=list->count;
    while (first<a && first<b &&
           !memcmp(g->previous+first,list->items+first,sizeof(draw_instance))) first++;
    while (a>first && b>first &&
           !memcmp(g->previous+a-1,list->items+b-1,sizeof(draw_instance))) { a--; b--; }
    s->band=(RECT){0,0,list->width,list->height};
    if (!full && s->synced && s->partial && g->retained &&
        g->width==list->width && g->height==list->height && g->canvas==list->canvas &&
        g->source==list && g->epoch==list->epoch) {
        if (first==g->count && first==list->count) {
            s->band=(RECT){0};
            TRACE_TIME(reused);
            TRACE_SPAN("d3dretained",reused,reused,0);
            return true;
        }
        s->band=(RECT){list->width,list->height,0,0};
        extend_rect(&s->band,g->previous,first,a);
        extend_rect(&s->band,list->items,first,b);
    }
    g->retained=false;
    bool clipped=s->band.left || s->band.top || s->band.right!=list->width || s->band.bottom!=list->height;
    size_t begin=0,end=list->count;
    if (clipped) {
        // Redraw all overlapping layers, including unchanged text under a
        // moved overlay. Trim only the disjoint prefix and suffix.
        while (begin<end && !overlaps(list->items+begin,&s->band)) ++begin;
        while (end>begin && !overlaps(list->items+end-1,&s->band)) --end;
    }
    if (g->source!=list || g->epoch!=list->epoch) {
        g->source=list;
        g->epoch=list->epoch;
        g->uploaded=0;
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
    TRACE_TIME(uploaded);
    TRACE_SPAN("atlas",start,uploaded,bytes);
    // A shifted suffix is visually unchanged but lives at new buffer offsets.
    size_t last=g->count==list->count ? b : list->count;
    if (list->count>g->capacity) {
        draw_instance *p=realloc(g->previous,list->capacity*sizeof(*p));
        if (!p) return false;
        g->previous=p;
        ID3D11Buffer *buffer=NULL;
        D3D11_BUFFER_DESC desc={.ByteWidth=(UINT)(list->capacity*sizeof(draw_instance)),
            .Usage=D3D11_USAGE_DEFAULT,.BindFlags=D3D11_BIND_VERTEX_BUFFER};
        if (FAILED(ID3D11Device_CreateBuffer(s->device,&desc,NULL,&buffer))) return false;
        if (g->instances) ID3D11Buffer_Release(g->instances);
        g->instances=buffer;
        g->capacity=list->capacity;
        ++s->instance_allocations;
        first=0;
        last=list->count;
    }
    if (last>first) {
        UINT left=(UINT)(first*sizeof(draw_instance)),right=(UINT)(last*sizeof(draw_instance));
        D3D11_BOX box={left,0,0,right,1,1};
        ID3D11DeviceContext_UpdateSubresource(ctx,(ID3D11Resource *)g->instances,0,&box,
                                             list->items+first,0,0);
        memcpy(g->previous+first,list->items+first,right-left);
        s->instance_bytes+=right-left;
    }
    g->count=list->count;
    TRACE_TIME(submit);
    TRACE_SPAN("d3dinstances",uploaded,submit,(last-first)*sizeof(draw_instance));
    ID3D11Texture2D *back=NULL;
    ID3D11RenderTargetView *target=NULL;
    if (FAILED(IDXGISwapChain_GetBuffer(s->chain,0,&IID_ID3D11Texture2D,(void **)&back))) return false;
    HRESULT hr=ID3D11Device_CreateRenderTargetView(s->device,(ID3D11Resource *)back,NULL,&target);
    ID3D11Texture2D_Release(back);
    if (FAILED(hr)) return false;
    struct { float scale[2]; UINT canvas,pad; } grid={{2.f/list->width,-2.f/list->height},list->canvas,0};
    float clear[4]={((list->canvas>>16)&255)/255.f,((list->canvas>>8)&255)/255.f,
                    (list->canvas&255)/255.f,1.f};
    D3D11_VIEWPORT viewport={0,0,(float)list->width,(float)list->height,0,1};
    UINT stride=sizeof(draw_instance),offset=(UINT)(begin*sizeof(draw_instance));
    if (g->width!=list->width || g->height!=list->height || g->canvas!=list->canvas)
        ID3D11DeviceContext_UpdateSubresource(ctx,(ID3D11Resource *)g->size,0,NULL,&grid,0,0);
#ifdef TERMOLE_RENDER_TRACE
    gpu_timer *timer=begin_timer(s,submit);
#endif
    ID3D11DeviceContext_OMSetRenderTargets(ctx,1,&target,NULL);
    ID3D11DeviceContext_RSSetViewports(ctx,1,&viewport);
    ID3D11DeviceContext_RSSetState(ctx,g->scissor);
    ID3D11DeviceContext_RSSetScissorRects(ctx,1,&s->band);
    ID3D11DeviceContext_IASetPrimitiveTopology(ctx,D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ID3D11DeviceContext_VSSetConstantBuffers(ctx,0,1,&g->size);
    ID3D11DeviceContext_PSSetShader(ctx,g->ps,NULL,0);
    ID3D11DeviceContext_PSSetShaderResources(ctx,0,1,&g->view);
    if (clipped) {
        // ClearRenderTargetView ignores scissor state. A clipped paper quad
        // preserves the back buffer outside the DXGI dirty rectangle.
        ID3D11DeviceContext_IASetInputLayout(ctx,NULL);
        ID3D11DeviceContext_VSSetShader(ctx,g->clear_vs,NULL,0);
        ID3D11DeviceContext_Draw(ctx,4,0);
    } else ID3D11DeviceContext_ClearRenderTargetView(ctx,target,clear);
    if (begin<end) {
        ID3D11DeviceContext_IASetInputLayout(ctx,g->layout);
        ID3D11DeviceContext_IASetVertexBuffers(ctx,0,1,&g->instances,&stride,&offset);
        ID3D11DeviceContext_VSSetShader(ctx,g->vs,NULL,0);
        ID3D11DeviceContext_DrawInstanced(ctx,4,(UINT)(end-begin),0,0);
        ++s->glyph_batches;
        s->glyph_instances+=end-begin;
        ID3D11Buffer *unbound=NULL;
        offset=0;
        ID3D11DeviceContext_IASetVertexBuffers(ctx,0,1,&unbound,&stride,&offset);
    }
#ifdef TERMOLE_RENDER_TRACE
    if (timer) {
        ID3D11DeviceContext_End(ctx,(ID3D11Asynchronous *)timer->end);
        ID3D11DeviceContext_End(ctx,(ID3D11Asynchronous *)timer->clock);
    }
#endif
    ID3D11DeviceContext_RSSetState(ctx,NULL);
    ID3D11ShaderResourceView *empty=NULL;
    ID3D11DeviceContext_PSSetShaderResources(ctx,0,1,&empty);
    ID3D11DeviceContext_OMSetRenderTargets(ctx,0,NULL,NULL);
    ID3D11RenderTargetView_Release(target);
    TRACE_TIME(done);
    TRACE_SPAN("draw",submit,done,end-begin);
    TRACE_SPAN("d3darea",done,done,(uint64_t)(s->band.right-s->band.left)*(s->band.bottom-s->band.top));
    g->width=list->width;
    g->height=list->height;
    g->canvas=list->canvas;
    g->retained=true;
    return true;
}

bool win_glyph_render(win_surface *s,const draw_list *list)
{
    return render(s,list,false);
}

bool win_glyph_render_full(win_surface *s,const draw_list *list)
{
    return render(s,list,true);
}
