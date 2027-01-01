#define _WIN32_WINNT 0x0A00
#define COBJMACROS
#include "gui/gdi_render.h"
#include <dwrite.h>
#include <d2d1.h>
#include "gui/win_surface.h"
#include "core/links.h"
#include "config.h"
#include "win_caption.h"
#include "gui/find.h"
#include "font_geometry_probe.h"

#include <stdio.h>
#include <math.h>
#include <string.h>

static int failures = 0;

static void check(int condition, const char* what)
{
    if (condition) {
        printf("PASS: %s\n", what);
    } else {
        fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

static int CALLBACK installed(const LOGFONTW *font, const TEXTMETRICW *metric, DWORD type, LPARAM data)
{
    (void)font;
    (void)metric;
    (void)type;
    *(int *)data = 1;
    return 0;
}

static int matches_face(termole_gdi_renderer *font,unsigned style,unsigned index,
                        const wchar_t *name,unsigned weight,unsigned slant,double size)
{
    LOGFONTW actual;
    termole_face request;
    double em;
    HFONT handle=termole_gdi_face(font,style,index,&em,&request);
    return handle && GetObjectW(handle,sizeof actual,&actual)==sizeof actual &&
        !_wcsicmp(name,actual.lfFaceName) && actual.lfWeight==(LONG)weight &&
        !!actual.lfItalic==!!slant && actual.lfHeight==-(int)(size+0.5) &&
        request.weight==weight && request.slant==slant && em==size;
}

static void variants(void)
{
    startup_config cfg={0};
    if (!config_lua_text("return { main = { font = 'Consolas:weight=semibold, Courier New:weight=black:slant=oblique', font_bold_italic = 'Consolas, Courier New:weight=light:slant=roman' } }",&cfg)) {
        check(0,"font list parser"); return;
    }
    termole_gdi_renderer *font=termole_gdi_create_sized(L"Consolas,Courier New",16,0,&cfg.face_sizes,(termole_zoom){0},96);
    const unsigned weights[]={600,700,600,300},slants[]={0,0,2,0};
    for (unsigned i=0;i<4;++i) {
        check(matches_face(font,i,0,L"Consolas",weights[i],slants[i],16),"primary weight and slant");
        check(matches_face(font,i,1,L"Courier New",i==3 ? 300 : 900,i==3 ? 0 : 1,16),"fallback weight and slant");
    }
    termole_gdi_destroy(font);
    check(config_lua_text("return { main = { dpi_aware = true, font = 'Missing:size=12, Consolas:pixelsize=18, Courier New:size=9', font_bold = 'Consolas:size=10:weight=bold, Courier New:pixelsize=15' } }",&cfg),"per-face sizes");
    font=termole_gdi_create_sized(L"Missing,Consolas,Courier New",32,0,&cfg.face_sizes,(termole_zoom){0},192);
    for (unsigned i=0;i<4;++i)
        check(matches_face(font,i,1,L"Courier New",i==3 ? 700 : 400,i>=2 ? 2 : 0,i==1 ? 15 : 24),"ordered face sizes");
    check(matches_face(font,0,0,L"Consolas",400,0,18),"first available family determines grid");
    termole_gdi_destroy(font);
    check(config_lua_text("return { main = { font_bold = 'Consolas', font_italic = 'Missing, Courier New:size=12:slant=italic', font_bold_italic = 'TermenMissingFont' } }",&cfg),"explicit styles");
    font=termole_gdi_create_sized(L"Consolas",20,0,&cfg.face_sizes,(termole_zoom){0},96);
    termole_gdi_renderer *normal=termole_gdi_create(L"Consolas",20,0);
    check(font && normal && termole_gdi_cell_height(font)==termole_gdi_cell_height(normal) &&
          termole_gdi_cell_width(font)==termole_gdi_cell_width(normal),"styles keep grid");
    check(matches_face(font,1,0,L"Consolas",400,0,20) && matches_face(font,2,0,L"Courier New",400,2,16) &&
          matches_face(font,3,0,L"Consolas",700,2,20),"explicit regular, italic and unavailable style");
    termole_gdi_destroy(font);
    termole_gdi_destroy(normal);
    check(config_lua_text("return { main = { dpi_aware = true, font = 'Consolas:pixelsize=16', font_bold = 'Consolas:size=12', font_italic = 'Consolas:pixelsize=18' } }",&cfg),"mixed units");
    font=termole_gdi_create_sized(L"Consolas",16,0,&cfg.face_sizes,(termole_zoom){0},192);
    const double sizes[]={16,32,18,16};
    for (unsigned i=0;i<4;++i)
        check(matches_face(font,i,0,L"Consolas",i==3 ? 700 : 400,i==3 ? 2 : 0,sizes[i]),"physical variant sizes");
    termole_gdi_destroy(font);
}

static void fractional_grid(void)
{
    const unsigned dpis[]={96,120,144,168,192,288};
    const double factors[]={0.5,1,1.1,2,3};
    for (unsigned i=0;i<ARRAYSIZE(dpis);++i) for (unsigned j=0;j<ARRAYSIZE(factors);++j) {
        unsigned dpi=dpis[i];
        termole_zoom zoom={.factor=factors[j]};
        double em=termole_font_pixels(zoom,16.37,dpi);
        termole_gdi_renderer *font=termole_gdi_create(L"Consolas",em,0);
        if (!font) { check(0,"fractional grid font"); return; }
        int cw=(int)termole_gdi_cell_width(font),ch=(int)termole_gdi_cell_height(font);
        int baseline=termole_gdi_baseline(font);
        grid_layout pad;
        RECT area;
        int ok=baseline>0 && baseline<=ch && grid_scale((grid_layout){8,8,8,8},dpi,&pad) &&
            termole_gdi_client_rect(font,pad,dpi,false,109,31,&area) &&
            grid_cells(area.right-grid_horizontal(pad),cw)==109 &&
            grid_cells(area.bottom-grid_vertical(pad),ch)==31 &&
            termole_gdi_client_rect(font,pad,dpi,true,640,480,&area) &&
            area.right==(LONG)(640*dpi/96) && area.bottom==(LONG)(480*dpi/96) &&
            !termole_gdi_client_rect(font,pad,dpi,false,32767,30,&area) &&
            termole_gdi_client_rect(font,pad,dpi,false,80,24,&area) &&
            grid_cells(area.right-2*pad.left,cw)==80 && grid_cells(area.bottom-2*pad.top,ch)==24 &&
            grid_cells(-grid_horizontal(pad),cw)==1 && grid_cells(-grid_vertical(pad),ch)==1 &&
            termole_gdi_client_rect(font,pad,96,true,32767,32767,&area) &&
            !termole_gdi_client_rect(font,pad,120,true,32767,1,&area) &&
            !termole_gdi_client_rect(font,pad,96,true,0,1,&area);
        fprintf(ok ? stdout : stderr,"dpi=%u zoom=%g em=%g cell=%dx%d baseline=%d\n",dpi,factors[j],em,cw,ch,baseline);
        check(ok,"fractional DPI and zoom grid round trip");
        termole_gdi_destroy(font);
    }
}

static void label_suffixes(HDC dc)
{
    termole_gdi_renderer *r=termole_gdi_create(L"Consolas",24,0);
    if (!r) { check(0,"label renderer"); return; }
    termole_gdi_colors(r,0,0);
    int w=(int)termole_gdi_cell_width(r),h=(int)termole_gdi_cell_height(r);
    termole_style s={.has_jump_colors=1,.jump_fg=0xff0000,.jump_bg=0xff};
    COLORREF sample[4][64*64]={0};
    if (w>64 || h>64) { check(0,"label metrics"); termole_gdi_destroy(r); return; }
    for (int i=0;i<4;++i) {
        termole_vt *vt=NULL;
        termole_alphabet alphabet;
        check(termole_parse_alphabet(i==1 ? "éä" : "äé",&alphabet),"BMP alphabet");
        if (termole_vt_create(16,3,&vt)!=TERMOLE_CORE_OK) { check(0,"label VT"); break; }
        const char *input=i<2 ? "https://a.org" : "https://a.org\r\nhttps://b.org\r\nhttps://c.org";
        check(termole_vt_feed(vt,input,strlen(input))==TERMOLE_CORE_OK,"label input");
        termole_links *links=termole_links_capture(vt,-1,&alphabet,true);
        if (i>=2) check(!termole_links_input(links,0xe4),"partial label");
        termole_frame f={.columns=16,.rows=3};
        check(termole_links_frame(links,&s,&f,false),"filter label frame");
        termole_gdi_paint(r,dc,&f,0);
        int ink=0;
        for (int y=0;y<h;++y) for (int x=0;x<w;++x) {
            COLORREF c=GetPixel(dc,x,y+(i==3 ? 2*h : 0));
            sample[i][y*w+x]=c;
            ink+=GetRValue(c)>32;
        }
        check((ink>0)==(i!=3),"only matching URL labels have red ink");
        termole_links_free(links);
        termole_vt_free(vt);
    }
    check(memcmp(sample[0],sample[1],w*h*sizeof(COLORREF))!=0 &&
          !memcmp(sample[1],sample[2],w*h*sizeof(COLORREF)),"filtered BMP suffix matches a standalone glyph");
    termole_gdi_destroy(r);
}

static bool matches_upload(const D3D11_MAPPED_SUBRESOURCE *map,const win_surface *s,
                           const uint32_t *expected)
{
    double linear[256];
    for (unsigned i=0;i<256;i++) {
        double x=i/255.0;
        linear[i]=x<=0.04045 ? x/12.92 : pow((x+0.055)/1.055,2.4);
    }
    for (int y=0;y<s->height;y++) {
        const uint32_t *row=(const uint32_t *)((const BYTE *)map->pData+y*map->RowPitch);
        for (int x=0;x<s->width;x++) {
            unsigned rgb=expected[y*s->width+x]&0xffffff;
            unsigned alpha=s->argb ? expected[y*s->width+x]>>24 : 255;
            if (s->depth==8) {
                if ((row[x]&0xffffff)!=rgb || (s->argb && row[x]>>24!=alpha)) return false;
                continue;
            }
            for (int c=0;c<4;c++) {
                unsigned channel=c==3 ? 255 : (rgb>>(16-c*8))&255;
                if (s->depth==10) {
                    unsigned max=c==3 ? 3 : 1023;
                    unsigned actual=(row[x]>>(c*10))&max;
                    unsigned a2=(alpha*3+127)/255;
                    unsigned wanted=c==3 ? a2 : alpha ? (channel*(max/3)*a2+alpha/2)/alpha : 0;
                    if (actual!=wanted) return false;
                } else {
                    unsigned bits=((const uint16_t *)row)[4*x+c];
                    int e=bits>>10;
                    double value=ldexp((bits&1023)+(e ? 1024 : 0),e ? e-25 : -24);
                    double wanted=linear[channel];
                    if (s->argb) {
                        double v=alpha ? (double)channel/alpha : 0;
                        wanted=c==3 ? alpha/255.0 : alpha/255.0*
                            (v<=0.04045 ? v/12.92 : pow((v+0.055)/1.055,2.4));
                    }
                    if (fabs(value-wanted)>0.0005) return false;
                }
            }
        }
    }
    return true;
}

static bool read_surface_pixels(win_surface *s,unsigned depth,const uint32_t *expected)
{
    ID3D11Texture2D *texture=NULL,*read=NULL;
    if (FAILED(IDXGISwapChain_GetBuffer(s->chain,0,&IID_ID3D11Texture2D,(void **)&texture))) return false;
    D3D11_TEXTURE2D_DESC desc;
    ID3D11Texture2D_GetDesc(texture,&desc);
    DXGI_FORMAT format=depth==8 ? DXGI_FORMAT_B8G8R8A8_UNORM :
        depth==10 ? DXGI_FORMAT_R10G10B10A2_UNORM : DXGI_FORMAT_R16G16B16A16_FLOAT;
    bool ok=desc.Width==(UINT)s->width && desc.Height==(UINT)s->height && desc.Format==format;
    desc.Usage=D3D11_USAGE_STAGING;
    desc.BindFlags=desc.MiscFlags=0;
    desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    if (FAILED(ID3D11Device_CreateTexture2D(s->device,&desc,NULL,&read))) ok=false;
    if (ok) {
        ID3D11DeviceContext_CopyResource(s->context,(ID3D11Resource *)read,(ID3D11Resource *)texture);
        D3D11_MAPPED_SUBRESOURCE mapped;
        if (FAILED(ID3D11DeviceContext_Map(s->context,(ID3D11Resource *)read,0,D3D11_MAP_READ,0,&mapped))) ok=false;
        else {
            uint32_t *first=mapped.pData;
            uint32_t *last=(uint32_t *)((BYTE *)mapped.pData+(s->height-1)*mapped.RowPitch);
            if (expected) ok=matches_upload(&mapped,s,expected);
            else if (depth==16) {
                uint16_t *red=(uint16_t *)first,*blue=(uint16_t *)last+4*(s->width-1);
                ok=red[0]==0x3c00 && !red[1] && !red[2] && red[3]==0x3c00 &&
                   !blue[0] && !blue[1] && blue[2]==0x3c00 && blue[3]==0x3c00;
            } else if (depth==10) ok=first[0]==0xc00003ffu && last[s->width-1]==0xfff00000u;
            else ok=(first[0]&0xffffff)==0xff0000 && (last[s->width-1]&0xffffff)==255;
            ID3D11DeviceContext_Unmap(s->context,(ID3D11Resource *)read,0);
        }
    }
    if (read) ID3D11Texture2D_Release(read);
    ID3D11Texture2D_Release(texture);
    return ok;
}

static bool read_surface(win_surface *s,unsigned depth)
{
    return read_surface_pixels(s,depth,NULL);
}

/* A single Sixel with three cell-height stripes. Six-pixel bands can
   straddle cell boundaries, so emit a separate mask for each color. */
static bool warp_stripes(termole_vt *vt,int ch,bool erase_middle,const termole_frame **frame)
{
    char data[1024]="\033c\033[1;2H\033P7;1q#1;2;100;0;0#2;2;0;100;0#3;2;0;0;100";
    size_t n=strlen(data);
    for (int y=0;y<3*ch;y+=6) {
        for (int i=0;i<3;i++) {
            if (erase_middle && i==1) continue;
            int mask=0;
            for (int bit=0;bit<6;bit++) if ((y+bit)/ch==i) mask|=1<<bit;
            if (!mask) continue;
            int count=snprintf(data+n,sizeof data-n,"#%d!16%c$",i+1,'?'+mask);
            if (count<0 || (size_t)count+3>=sizeof data-n) return false;
            n+=count;
        }
        if (y+6<3*ch) data[n++]='-';
    }
    data[n++]='\033';
    data[n++]='\\';
    return termole_vt_feed(vt,data,n)==TERMOLE_CORE_OK &&
           termole_vt_frame(vt,frame)==TERMOLE_CORE_OK && (*frame)->extended;
}

static bool desktop_fonts;

static int sample_ownership(HWND window,POINT origin,int w,int h)
{
    int owned=0;
    for (int y=0;y<3;y++) for (int x=0;x<3;x++) {
        POINT p={origin.x+x*(w-1)/2,origin.y+y*(h-1)/2};
        owned+=WindowFromPoint(p)==window;
    }
    return owned;
}

static void check_desktop(HWND window,const uint32_t *expected,int w,int h)
{
    if (!desktop_fonts) return;
    POINT origin={0};
    HDC screen=GetDC(NULL),capture=CreateCompatibleDC(screen);
    BITMAPINFO info={0};
    info.bmiHeader=(BITMAPINFOHEADER){.biSize=sizeof(BITMAPINFOHEADER),.biWidth=w,.biHeight=-h,
                                      .biPlanes=1,.biBitCount=32};
    uint32_t *actual=NULL;
    HBITMAP image=CreateDIBSection(capture,&info,DIB_RGB_COLORS,(void **)&actual,NULL,0);
    HGDIOBJ old=image ? SelectObject(capture,image) : NULL;
    int diff=w*h;
    if (old && screen && ClientToScreen(window,&origin)) {
        for (int i=0;i<50 && diff;i++) {
            Sleep(20);
            if (sample_ownership(window,origin,w,h)!=9) {
                if (i%10==0) {
                    fprintf(stderr,"font window obscured, retrying at (%ld,%ld)\n",origin.x,origin.y);
                    SetWindowPos(window,HWND_TOPMOST,0,0,0,0,
                                 SWP_SHOWWINDOW|SWP_NOACTIVATE|SWP_NOSIZE|SWP_NOMOVE);
                    UpdateWindow(window);
                }
                continue;
            }
            if (!BitBlt(capture,0,0,w,h,screen,origin.x,origin.y,SRCCOPY|CAPTUREBLT) || !GdiFlush()) break;
            if (sample_ownership(window,origin,w,h)!=9) continue;
            diff=0;
            for (int j=0;j<w*h;j++) diff+=((actual[j]^expected[j])&0xffffff)!=0;
        }
    }
    if (diff) {
        int owned=sample_ownership(window,origin,w,h);
        fprintf(stderr,"desktop mismatches: %d of %d, window owns %d/9 sample points at (%ld,%ld)\n",
                diff,w*h,owned,origin.x,origin.y);
    }
    check(!diff,"desktop RGB matches font frame");
    if (old) SelectObject(capture,old);
    if (image) DeleteObject(image);
    if (capture) DeleteDC(capture);
    if (screen) ReleaseDC(NULL,screen);
}

static void check_software_window(termole_gdi_renderer *r,const termole_frame *frame,
                                  const uint32_t *expected,int w,int h)
{
    if (!desktop_fonts) return;
    HWND window=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST,L"STATIC",L"Software fonts",WS_POPUP|SS_NOTIFY,
                                40,160,w,h,NULL,NULL,GetModuleHandleW(NULL),NULL);
    if (!window) { check(0,"software font window"); return; }
    ShowWindow(window,SW_SHOWNOACTIVATE);
    UpdateWindow(window);
    HDC dc=GetDC(window);
    if (dc) {
        termole_gdi_paint_client(r,dc,frame,1,w,h);
        GdiFlush();
        ReleaseDC(window,dc);
        check_desktop(window,expected,w,h);
    } else check(0,"software font window DC");
    DestroyWindow(window);
}

static void weight_frames(HWND window,HDC dc,uint32_t *pixels,int w,int h,termole_vt *vt)
{
    unsigned coverage[2]={0};
    for (int bold=0;bold<2;bold++) {
        startup_config cfg={0};
        char configured[128];
        snprintf(configured,sizeof configured,"return {font='Consolas:pixelsize=32:weight=%s',gamma_correct_blending=true}",bold?"bold":"regular");
        if (!config_lua_text(configured,&cfg)) { check(0,"weight Lua"); return; }
        cfg.face_sizes.surface_depth=8;
        termole_gdi_renderer *r=termole_gdi_create_sized(L"Consolas",32,0,&cfg.face_sizes,(termole_zoom){0},96);
        if (!r) { check(0,"weight renderer"); return; }
        int cw=termole_gdi_cell_width(r),ch=termole_gdi_cell_height(r);
        const char text[]="\033c\033[?25lH";
        const termole_frame *frame=NULL;
        check(matches_face(r,0,0,L"Consolas",bold?700:400,0,32),"configured normal face weight");
        if (cw<=w && ch<=h && !termole_vt_resize_grid(vt,2,1,cw,ch) &&
            !termole_vt_feed(vt,text,sizeof text-1) && !termole_vt_frame(vt,&frame)) {
            termole_gdi_colors(r,0xffffff,0);
            termole_gdi_paint_client(r,dc,frame,1,w,h);
            GdiFlush();
            check_software_window(r,frame,pixels,w,h);
            for (int y=0;y<ch;y++) for (int x=0;x<cw;x++)
                coverage[bold]+=(pixels[y*w+x]>>8)&255;
            win_surface *s=termole_gdi_surface(r);
            check(win_surface_draw(s,window,pixels,w,h,8,1,D3D_DRIVER_TYPE_WARP) &&
                  read_surface_pixels(s,8,pixels),"weight WARP upload");
            check_desktop(window,pixels,w,h);
        } else check(0,"weight grid");
        termole_gdi_destroy(r);
    }
    printf("H coverage regular=%u bold=%u\n",coverage[0],coverage[1]);
    check(coverage[0] && coverage[1]>coverage[0],"bold weight increases ink");
}

static void mixed_faces(HWND window,HDC dc,uint32_t *pixels,int w,int h,termole_vt *vt,
                        uint32_t *software,uint32_t *original)
{
    const char text[]="\033c\033[?25lH \033[1mH \033[0m😀\033[1m😀"
        "\033[2;1H\033[0;1;38;2;24;116;67;48;2;24;116;67mHH"
        "\033[4;58;2;255;0;0mH\033[24;38;2;255;255;255mH";
    const termole_frame *frame=NULL;

    for (int gamma=0;gamma<2;gamma++) {
        startup_config cfg={0};
        char configured[256];
        snprintf(configured,sizeof configured,"return { main = { font = 'Consolas:pixelsize=32:antialias=false, Segoe UI Emoji:antialias=true', font_bold = 'Consolas:antialias=true', gamma_correct_blending = %s } }",gamma ? "true" : "false");
        if (!config_lua_text(configured,&cfg) || cfg.face_sizes.gamma_correct!=gamma) {
            check(0,"mixed font Lua and gamma");
            return;
        }
        cfg.face_sizes.surface_depth=8;
        termole_gdi_renderer *r=termole_gdi_create_sized(L"Consolas,Segoe UI Emoji",32,0,&cfg.face_sizes,(termole_zoom){0},96);
        if (!r) { check(0,"mixed face renderer"); return; }
        int cw=termole_gdi_cell_width(r),ch=termole_gdi_cell_height(r);
        if (8*cw>w || 2*ch>h ||
            termole_vt_resize_grid(vt,8,2,cw,ch)!=TERMOLE_CORE_OK ||
            termole_vt_feed(vt,text,sizeof text-1)!=TERMOLE_CORE_OK ||
            termole_vt_frame(vt,&frame)!=TERMOLE_CORE_OK) {
            check(0,"mixed face grid");
            termole_gdi_destroy(r);
            return;
        }
        termole_gdi_colors(r,0xffffff,0);
        termole_gdi_paint_client(r,dc,frame,1,w,h);
        GdiFlush();
        memcpy(software,pixels,(size_t)w*h*sizeof *pixels);
        if (!gamma) memcpy(original,software,(size_t)w*h*sizeof *pixels);
        int solid=0,aliased=0,smooth=0,yellow[2]={0},changed=0,hard_changed=0;
        for (int y=0;y<ch;y++) for (int x=0;x<cw;x++) {
            uint32_t a=pixels[y*w+x]&0xffffff,b=pixels[y*w+2*cw+x]&0xffffff;
            solid+=a==0xffffff;
            aliased+=a!=0 && a!=0xffffff;
            smooth+=b!=0 && b!=0xffffff;
            changed+=b!=(original[y*w+2*cw+x]&0xffffff);
            hard_changed+=a!=(original[y*w+x]&0xffffff);
        }
        if (gamma) check(changed && !hard_changed,"gamma changes smooth edges only");
        if (gamma) {
            termole_gdi_precision(r,8,false);
            termole_gdi_paint_client(r,dc,frame,1,w,h);
            GdiFlush();
            check(!memcmp(original,pixels,(size_t)w*h*sizeof *pixels),"disabling gamma restores default glyphs");
            termole_gdi_precision(r,8,true);
            termole_gdi_paint_client(r,dc,frame,1,w,h);
            GdiFlush();
            check(!memcmp(software,pixels,(size_t)w*h*sizeof *pixels),"reenabling gamma restores linear glyphs");
        }
        for (int i=0;i<2;i++) for (int x=0;x<2*cw;x++) {
            uint32_t p=pixels[ch/2*w+(4+2*i)*cw+x];
            yellow[i]+=((p>>16)&255)>180 && ((p>>8)&255)>100 && (p&255)<100;
        }
        check(solid && !aliased && smooth,"mixed regular and bold smoothing");
        check(yellow[0]>=4 && yellow[1]>=4,"configured and fallback color emoji");
        int uniform=1,underline=0,contrast=0;
        for (int y=ch;y<2*ch;y++) for (int x=0;x<cw;x++) {
            for (int col=0;col<2;col++)
                if ((pixels[y*w+col*cw+x]&0xffffff)!=0x187443) uniform=0;
            underline+=(pixels[y*w+2*cw+x]&0xffffff)==0xff0000;
            contrast+=(pixels[y*w+3*cw+x]&0xffffff)==0xffffff;
        }
        check(uniform && underline>=cw && contrast>0,
              "equal ink and paper preserve decoration and subsequent contrast");
        check_software_window(r,frame,software,w,h);
        win_surface *s=termole_gdi_surface(r);
        if (win_surface_draw(s,window,pixels,w,h,8,1,D3D_DRIVER_TYPE_WARP)) {
            IDXGISwapChain *chain=s->chain;
            termole_gdi_colors(r,0xffffff,0xff0000);
            termole_gdi_present(r,window,dc,frame,1,w,h);
            check(s->chain==chain && termole_gdi_replay(r,dc,w,h) && GdiFlush() &&
                  (pixels[w*h-1]&0xffffff)==0xff0000 && read_surface_pixels(s,8,pixels),
                  "mixed WARP red background");
            termole_gdi_colors(r,0xffffff,0);
            termole_gdi_present(r,window,dc,frame,1,w,h);
            check(s->chain==chain && read_surface_pixels(s,8,software),"mixed WARP pixels match software after background change");
            check_desktop(window,software,w,h);
            /* Recreate a blank target after a rejected frame. An unchanged
               snapshot must still upload all cells, including color layers. */
            termole_frame rejected=*frame;
            rejected.cells=NULL;
            termole_gdi_present(r,window,dc,&rejected,1,600,600);
            check(!termole_gdi_replay(r,dc,w,h),"rejected frame invalidates WARP replay");
            win_surface_close(s);
            memset(pixels,0,(size_t)w*h*sizeof *pixels);
            if (!win_surface_draw(s,window,pixels,w,h,8,1,D3D_DRIVER_TYPE_WARP)) {
                check(0,"recreate WARP font target");
                termole_gdi_destroy(r);
                return;
            }
            chain=s->chain;
            check(read_surface_pixels(s,8,pixels),"recreated WARP font target starts blank");
            termole_gdi_present(r,window,dc,frame,1,w,h);
            check(s->chain==chain && read_surface_pixels(s,8,software),
                  "recovered WARP font target matches every pre-failure pixel");
            check_desktop(window,software,w,h);
            const char hearts[]="\033[0m\033[2J\033[H❤\xef\xb8\x8f\033[1;4H❤\xef\xb8\x8e";
            if (termole_vt_feed(vt,hearts,sizeof hearts-1)==TERMOLE_CORE_OK &&
                termole_vt_frame(vt,&frame)==TERMOLE_CORE_OK) {
                termole_gdi_colors(r,0xffffff,0x0000ff);
                termole_gdi_paint_client(r,dc,frame,1,w,h);
                GdiFlush();
                int reds=0,whites=0;
                for (int x=0;x<2*cw;x++) {
                    uint32_t p=pixels[ch/2*w+x];
                    reds+=((p>>16)&255)>160 && ((p>>8)&255)<120 && (p&255)<120;
                    whites+=(pixels[ch/2*w+3*cw+x]&0xffffff)==0xffffff;
                }
                check(reds>=4 && whites>=4 && (pixels[w*h-1]&0xffffff)==0xff,
                      "VS16 color heart and VS15 text heart on blue");
                check_software_window(r,frame,pixels,w,h);
                termole_gdi_present(r,window,dc,frame,1,w,h);
                check(s->chain==chain && read_surface_pixels(s,8,pixels),"WARP and software hearts match");
                check_desktop(window,pixels,w,h);
            } else check(0,"heart variation frame");
        } else check(0,"mixed WARP setup");
        termole_gdi_destroy(r);
    }
}

static void warp_scene(unsigned requested)
{
    enum { w=180,h=96 };
    const unsigned depth=requested ? requested : 16;
    termole_face_sizes sizes={.surface_depth=requested,.gamma_correct=1};
    termole_gdi_renderer *r=termole_gdi_create_sized(L"Consolas",16,0,&sizes,(termole_zoom){0},96);
    HWND window=CreateWindowExW(WS_EX_TOOLWINDOW|(desktop_fonts ? WS_EX_TOPMOST : 0),L"STATIC",L"scene",WS_POPUP|(desktop_fonts ? SS_NOTIFY : 0),
                                0,0,160,84,NULL,NULL,GetModuleHandleW(NULL),NULL);
    HDC dc=CreateCompatibleDC(NULL);
    BITMAPINFO info={0};
    info.bmiHeader=(BITMAPINFOHEADER){.biSize=sizeof(BITMAPINFOHEADER),.biWidth=w,.biHeight=-h,
                                     .biPlanes=1,.biBitCount=32};
    uint32_t *pixels=NULL;
    HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,(void **)&pixels,NULL,0);
    HGDIOBJ old=bitmap ? SelectObject(dc,bitmap) : NULL;
    termole_vt *vt=NULL;
    const termole_frame *snapshot=NULL;
    termole_vt *shifted=NULL;
    const termole_frame *moved=NULL;
    if (!r || !window || !old || termole_vt_create(12,4,&vt)!=TERMOLE_CORE_OK) {
        check(0,"WARP scene setup");
        goto done;
    }
    int cw=(int)termole_gdi_cell_width(r),ch=(int)termole_gdi_cell_height(r);
    const char data[]="\033[3;2H\033P7;1q#1;2;100;0;0?!7~#2;2;0;0;100!8~\033\\"
        "\033]12;#ff00ff\a\033[2 q\033[1;2H\033[38;2;255;255;255mH\033[1;5H😀\033[2;2H  \033[2;8H";
    if (cw*12>w || ch*4>h || termole_vt_resize_grid(vt,12,4,cw,ch)!=TERMOLE_CORE_OK ||
        termole_vt_feed(vt,data,sizeof data-1)!=TERMOLE_CORE_OK ||
        termole_vt_select_range(vt,1,1,1,2,1)!=TERMOLE_CORE_OK ||
        termole_vt_frame(vt,&snapshot)!=TERMOLE_CORE_OK || !snapshot->extended) {
        check(0,"WARP image frame");
        goto done;
    }
    const char up[]="\033[2;2H\033P7;1q#1;2;100;0;0?!7~#2;2;0;0;100!8~\033\\";
    if (termole_vt_create(12,4,&shifted)!=TERMOLE_CORE_OK ||
        termole_vt_resize_grid(shifted,12,4,cw,ch)!=TERMOLE_CORE_OK ||
        termole_vt_feed(shifted,up,sizeof up-1)!=TERMOLE_CORE_OK ||
        termole_vt_frame(shifted,&moved)!=TERMOLE_CORE_OK || !moved->extended) {
        check(0,"WARP shifted Sixel setup");
        goto done;
    }
    termole_style style={.selection_bg=0x00ff00,.has_selection_bg=1,.cursor_dpi=96};
    termole_gdi_colors(r,0xffffff,0x256ded);
    termole_gdi_style(r,&style);
    win_surface *s=termole_gdi_surface(r);
    if (!win_surface_draw(s,window,pixels,160,84,depth,1,D3D_DRIVER_TYPE_WARP) ||
        !SetWindowPos(window,NULL,0,0,w,h,SWP_NOZORDER|SWP_NOACTIVATE)) {
        check(0,"WARP scene resize");
        goto done;
    }
    IDXGISwapChain *chain=s->chain;
    termole_frame frame=*snapshot;
    termole_cell cells[48];
    memcpy(cells,frame.cells,sizeof cells);
    frame.cells=cells;
    static uint32_t base[w*h];
    for (int step=0;step<11;step++) {
        frame.extended=step==5 || step==6 ? snapshot->extended : NULL;
        if (step==7) frame.extended=moved->extended;
        frame.cursor_row=step ? 1 : 0;
        frame.cursor_column=step ? 7 : 1;
        frame.cursor_code=step>=9 ? 6 : 2;
        if (step>=9) {
            style.beam=step==9 ? 1 : 4;
            termole_gdi_style(r,&style);
        }
        cells[25]=snapshot->cells[25];
        if (step==2 || step==3) cells[25]=(termole_cell){.width=1,.foreground=0xff0000,
            .background_is_default=1,.codepoint_count=1,.codepoints={step==2 ? 'A' : 'B'}};
        termole_gdi_present(r,window,dc,&frame,1,w,h);
        if (!step && !s->synced)
            check(GetPixel(dc,w-1,h-1)==RGB(0x25,0x6d,0xed),"occluded precision frame fills padding before replay");
        if (s->chain!=chain || s->depth!=depth || s->width!=w || s->height!=h ||
            !termole_gdi_replay(r,dc,w,h) || !GdiFlush() || !read_surface_pixels(s,depth,pixels)) {
            fprintf(stderr,"WARP mismatch depth=%u step=%d\n",requested,step);
            check(0,"all swap chain pixels match composited frame");
            goto done;
        }
        if (step==1) memcpy(base,pixels,sizeof base);
        if (step==2 || step==3) {
            size_t row=w*ch;
            check(!memcmp(base,pixels,2*row*4) && memcmp(base+2*row,pixels+2*row,row*4) &&
                  !memcmp(base+3*row,pixels+3*row,sizeof base-3*row*4),"edit changes only row three");
        }
        if (step==4 || step==8) check(!memcmp(base,pixels,sizeof base),"removal restores original frame");
        if (step==7) {
            int sx=(ch+2)*w+cw;
            size_t row=w*ch;
            check((pixels[sx+2]&0xffffff)==0xff0000 && (pixels[sx+10]&0xffffff)==255,
                  "shifted Sixel covers selection");
            check((pixels[sx]&0xffffff)==0x00ff00 && (pixels[(ch+6)*w+cw+2]&0xffffff)==0x00ff00,
                  "selection remains visible below Sixel");
            check(!memcmp(base,pixels,row*4) &&
                  !memcmp(base+2*row,pixels+2*row,sizeof base-2*row*4),
                  "moving Sixel restores old row and preserves surrounding rows");
        }
        if (step==5 || step==6) {
            int sx=(2*ch+2)*w+cw;
            check((pixels[sx+2]&0xffffff)==0xff0000 && (pixels[sx+10]&0xffffff)==255,"red and blue Sixel");
            check((pixels[0]&0xffffff)==0x256ded && (pixels[w*h-1]&0xffffff)==0x256ded &&
                  (pixels[(ch+1)*w+cw+1]&0xffffff)==0x00ff00 &&
                  (pixels[(ch+1)*w+7*cw+1]&0xffffff)==0xff00ff,"WARP margins, selection and cursor");
            int white=0,yellow=0;
            for (int y=0;y<ch;y++) for (int x=cw;x<6*cw;x++) {
                uint32_t p=pixels[y*w+x];
                unsigned red=(p>>16)&255,green=(p>>8)&255,blue=p&255;
                white+=x<2*cw && red>180 && green>180 && blue>180;
                yellow+=x>=4*cw && red>180 && green>100 && blue<100;
            }
            check(white>=4 && yellow>=4,"white glyph and color emoji");
        }
        if (step>=9) check((pixels[(ch+1)*w+7*cw+2]&0xffffff)==(step==9 ? 0x256ded : 0xff00ff),
                          "beam thickness invalidates pixels");
    }
    static uint32_t before[w*h];
    style.selection_bg=0xff8000;
    termole_gdi_style(r,&style);
    frame.cursor_code=2;
    for (int pass=0;pass<4;pass++) {
        if ((pass==0 || pass==2) && !warp_stripes(shifted,ch,pass==2,&moved)) {
            check(0,"three-row Sixel setup");
            goto done;
        }
        frame.extended=pass==3 ? NULL : moved->extended;
        frame.cursor_visible=pass==0 || pass==3;
        if (pass==3) {
            style.selection_bg=0x00ff00;
            termole_gdi_style(r,&style);
        }
        termole_gdi_present(r,window,dc,&frame,1,w,h);
        if (s->chain!=chain || !termole_gdi_replay(r,dc,w,h) ||
            !GdiFlush() || !read_surface_pixels(s,depth,pixels)) {
            check(0,"three-row WARP readback");
            goto done;
        }
        if (pass==3) {
            check(!memcmp(base,pixels,sizeof base),"clearing three-row Sixel restores full frame");
            break;
        }
        size_t row=w*ch;
        if (!pass) memcpy(before,pixels,sizeof before);
        else check(!memcmp(before,pixels,row*4) &&
                   !memcmp(before+2*row,pixels+2*row,sizeof before-2*row*4),
                   "cursor and stripe changes preserve pixels outside middle row");
        check((pixels[cw+2]&0xffffff)==0xff0000 &&
              (pixels[2*row+cw+2]&0xffffff)==255,"red and blue stripes");
        check((pixels[row+w+7*cw+1]&0xffffff)==(pass ? 0x256ded : 0xff00ff),
              "cursor disappears without erasing stripes");
        bool exact=true;
        for (int y=ch;y<2*ch;y++) for (int x=0;x<16;x++) {
            uint32_t expected=pass!=2 ? 0x00ff00 : x<2*cw ? 0xff8000 : 0x256ded;
            if ((pixels[y*w+cw+x]&0xffffff)!=expected) exact=false;
        }
        check(exact,"middle stripe reveals selection only when erased");
    }
    if (desktop_fonts) {
        SetWindowPos(window,HWND_TOPMOST,40,40,w,h,SWP_SHOWWINDOW|SWP_NOACTIVATE);
        UpdateWindow(window);
    }
    frame.colors=(termole_dynamic_colors){0};
    frame.cursor_visible=0;
    frame.extended=snapshot->extended;
    termole_gdi_present(r,window,dc,&frame,1,w,h);
    bool ready=s->synced;
    frame.extended=NULL;
    termole_gdi_present(r,window,dc,&frame,1,w,h);
    fprintf(stderr,"WARP depth=%u synced=%d band=%ld..%ld expected=%d..%d\n",
            requested,ready,s->band.top,s->band.bottom,2*ch,3*ch);
    if (ready || desktop_fonts)
        check(s->partial && s->band.top==2*ch && s->band.bottom==3*ch,"Present1 Sixel removal band");
    check(termole_gdi_replay(r,dc,w,h) && GdiFlush() && read_surface_pixels(s,depth,pixels),
          "Sixel removal matches CPU frame");
    frame.extended=moved->extended;
    termole_gdi_present(r,NULL,dc,&frame,1,w,h);
    cells[0].background_is_default=0;
    cells[0].background=0x123456;
    termole_gdi_present(r,window,dc,&frame,1,w,h);
    check(!s->band.top && s->band.bottom==h && termole_gdi_replay(r,dc,w,h) &&
          GdiFlush() && read_surface_pixels(s,depth,pixels),"full upload after redirected paint");
    const float levels[]={0.65f,0.3f,0,0.5f,1};
    for (unsigned i=0;i<ARRAYSIZE(levels);i++) {
        background_effect effect={.specified=true,.alpha=levels[i],.mode=ALPHA_ALL};
        termole_gdi_effect(r,&effect);
        termole_gdi_present(r,window,dc,&frame,1,w,h);
        check(s->chain==chain && s->argb && !s->band.top && s->band.bottom==h &&
              termole_gdi_replay(r,dc,w,h) && GdiFlush() &&
              pixels[w*h-1]>>24==(unsigned)(levels[i]*255+0.5f) &&
              read_surface_pixels(s,depth,pixels),"premultiplied color and alpha across swap chain");
        cells[25].background_is_default=0;
        cells[25].background=i%2 ? 0x3388ff : 0x22ffcc;
        bool partial=s->synced;
        termole_gdi_present(r,window,dc,&frame,1,w,h);
        check((!partial || (s->band.top==2*ch && s->band.bottom==3*ch)) &&
              termole_gdi_replay(r,dc,w,h) && GdiFlush() && read_surface_pixels(s,depth,pixels),
              "transparent partial update matches full CPU frame");
    }
    termole_gdi_effect(r,NULL);
    termole_gdi_present(r,window,dc,&frame,1,w,h);
    check(!s->argb && termole_gdi_replay(r,dc,w,h) && GdiFlush() &&
          read_surface_pixels(s,depth,pixels),"opaque swap chain after alpha");
    if (requested==8) {
        weight_frames(window,dc,pixels,w,h,shifted);
        mixed_faces(window,dc,pixels,w,h,shifted,base,before);
    }
done:
    if (shifted) termole_vt_free(shifted);
    if (vt) termole_vt_free(vt);
    if (r) termole_gdi_destroy(r);
    if (old) SelectObject(dc,old);
    if (bitmap) DeleteObject(bitmap);
    if (dc) DeleteDC(dc);
    if (window) DestroyWindow(window);
}

/* Recover the linear contribution from the premultiplied sRGB DIB that
   Windows receives. Raw channel bytes alone vary with background opacity. */
static double contribution(uint32_t pixel,int shift)
{
    double alpha=pixel>>24;
    if (!alpha) return 0;
    double x=((pixel>>shift)&255)/alpha;
    return alpha*(x<=0.04045 ? x/12.92 : pow((x+0.055)/1.055,2.4));
}

static void alpha_coverage_probe(void)
{
    enum { width=160,height=84 };
    termole_face_sizes sizes={.gamma_correct=1,.surface_depth=16};
    termole_gdi_renderer *r=termole_gdi_create_sized(L"Consolas",32,0,&sizes,(termole_zoom){0},96);
    HDC dc=CreateCompatibleDC(NULL);
    BITMAPINFO info={0};
    info.bmiHeader=(BITMAPINFOHEADER){.biSize=sizeof(BITMAPINFOHEADER),.biWidth=width,.biHeight=-height,
                                       .biPlanes=1,.biBitCount=32};
    uint32_t *pixels=NULL;
    HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,(void **)&pixels,NULL,0);
    HGDIOBJ old=bitmap ? SelectObject(dc,bitmap) : NULL;
    termole_vt *vt=NULL;
    const termole_frame *image=NULL;
    const char data[]="\033P7q#1;2;0;0;100!48~-!48~-!48~-!48~-!48~-!48~-!48~-!48~\033\\";
    if (!r || !old || termole_vt_create(2,2,&vt)!=TERMOLE_CORE_OK ||
        termole_vt_resize_grid(vt,2,2,48,48)!=TERMOLE_CORE_OK ||
        termole_vt_feed(vt,data,sizeof data-1)!=TERMOLE_CORE_OK ||
        termole_vt_frame(vt,&image)!=TERMOLE_CORE_OK || !image->extended) {
        check(0,"alpha probe and Sixel setup");
        goto done;
    }
    termole_cell cell={.width=1,.foreground=0xffffff,.background_is_default=1,
                        .codepoint_count=1,.codepoints={'H'}};
    termole_frame frame={.columns=1,.rows=1,.cells=&cell};
    static uint32_t samples[5][width*height];
    for (int mode=0;mode<5;mode++) {
        background_effect effect={.specified=true,.alpha=mode ? 0.5f : 1.0f};
        termole_gdi_effect(r,mode==4 ? NULL : &effect);
        termole_gdi_colors(r,0xffffff,mode==2 ? 0xff : 0);
        frame.extended=mode==3 ? image->extended : NULL;
        termole_gdi_present(r,NULL,dc,&frame,0,width,height);
        GdiFlush();
        memcpy(samples[mode],pixels,sizeof samples[mode]);
    }
    check(samples[0][0]==0xff000000 && samples[1][0]==0x80000000 &&
          samples[2][0]==0x80000080 && samples[3][0]==0xff0000ff,"premultiplied probe backgrounds");
    unsigned edges=0,errors=0;
    for (int i=0;i<width*height;i++) {
        unsigned red=(samples[0][i]>>16)&255;
        if (red<40 || red>220) continue;
        ++edges;
        if ((samples[4][i]&0xffffff)!=red*0x010101u) ++errors;
        double ink=contribution(samples[0][i],16);
        for (int j=1;j<=3;j++)
            if (fabs(contribution(samples[j][i],16)-ink)>2) ++errors;
        if (fabs(contribution(samples[2][i],0)-(255+ink)/2)>2 ||
            contribution(samples[3][i],0)<254) ++errors;
    }
    if (!edges || errors) fprintf(stderr,"alpha edges=%u errors=%u paper=%08x %08x %08x %08x\n",
        edges,errors,samples[0][0],samples[1][0],samples[2][0],samples[3][0]);
    check(edges && !errors,"white glyph coverage over black, translucent blue and Sixel");
done:
    if (vt) termole_vt_free(vt);
    if (old) SelectObject(dc,old);
    if (bitmap) DeleteObject(bitmap);
    if (dc) DeleteDC(dc);
    if (r) termole_gdi_destroy(r);
}

static void composition_probe(int gamma)
{
    termole_face_sizes sizes={.gamma_correct=gamma,.box_font=1};
    termole_gdi_renderer *r=termole_gdi_create_sized(L"Consolas",22,0,&sizes,(termole_zoom){0},96);
    termole_vt *vt=NULL;
    HDC dc=CreateCompatibleDC(NULL);
    HBITMAP bitmap=NULL;
    HGDIOBJ old=NULL;
    if (!r || !dc || termole_vt_create(12,4,&vt)!=TERMOLE_CORE_OK) {
        check(0,"composition setup");
        goto done;
    }
    int cw=(int)termole_gdi_cell_width(r),ch=(int)termole_gdi_cell_height(r);
    int w=12*cw,h=4*ch;
    BITMAPINFO info={0};
    info.bmiHeader=(BITMAPINFOHEADER){.biSize=sizeof(BITMAPINFOHEADER),.biWidth=w,.biHeight=-h,
                                       .biPlanes=1,.biBitCount=32};
    uint32_t *pixels=NULL;
    bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,(void **)&pixels,NULL,0);
    if (!bitmap || !(old=SelectObject(dc,bitmap)) || cw<10 || ch<7 ||
        termole_vt_resize_grid(vt,12,4,cw,ch)!=TERMOLE_CORE_OK) {
        check(0,"composition geometry");
        goto done;
    }
    termole_style style={.selection_fg=0x78a0c8,.selection_bg=0x102040,
        .has_selection_fg=1,.has_selection_bg=1,.dim_amount=2,.has_url_color=1,
        .url_color=0xff00ff,.url_style=1,.has_search_colors={1,1},
        .search_fg={0xffffff,0xffffff},.search_bg={0x80,0x800000}};
    termole_gdi_style(r,&style);
    termole_gdi_colors(r,0xffffff,0);
    /* With no background override the image uses Sixel palette entry zero. */
    vt_configure_sixel(vt,(sixel_config){.palette={.mask=1,.rgb={0x123456}}},UINT32_MAX);
    const char data[]="\033[?25l\033[48;2;0;0;0;38;2;0;255;0m \033]66;w=1;   █\a \033[0m"
        "\033[1;5H\033[38;2;0;255;0me\xcc\x81\033[2b\033]66;w=2;ABC\a\033[b\033[0m"
        "\033[2;1H\033P7q\"3;2;5;2#1;2;100;0;0!4B?\033\\"
        "\033[3;1H \033[2;8;53m\033]66;w=5;AB\a\033[0m "
        "\033[4;1H \033]66;w=5;https://a\a ";
    const termole_frame *snapshot=NULL;
    if (termole_vt_feed(vt,data,sizeof data-1)!=TERMOLE_CORE_OK ||
        termole_vt_select_range(vt,2,3,2,3,1)!=TERMOLE_CORE_OK ||
        termole_vt_frame(vt,&snapshot)!=TERMOLE_CORE_OK || snapshot->rows!=4 || snapshot->columns!=12) {
        check(0,"composition frame");
        goto done;
    }
    termole_frame frame=*snapshot;
    termole_cell cells[48];
    memcpy(cells,frame.cells,sizeof cells);
    cells[37].attributes|=TERMOLE_CELL_URL_HINT;
    frame.cells=cells;
    termole_gdi_paint_client(r,dc,&frame,1,w,h);
    GdiFlush();
    bool block=false,accent=false,sized=false,repeat=true,clear=true,selection=true,image=true,url=false;
    for (int y=0;y<ch;y++) {
        uint32_t *row=pixels+y*w;
        repeat=repeat && !memcmp(row+4*cw,row+5*cw,cw*4) && !memcmp(row+4*cw,row+6*cw,cw*4) &&
               !memcmp(row+7*cw,row+9*cw,2*cw*4);
        for (int x=0;x<cw;x++) {
            if (x>=cw*3/4 && (row[cw+x]&0xff00)>0x6400) block=true;
            if (row[2*cw+x]&0xff00) clear=false;
            if ((row[4*cw+x]&0xff00)>0x6400) accent=true;
            if ((row[7*cw+x]&0xff00)>0x6400 || (row[8*cw+x]&0xff00)>0x6400) sized=true;
        }
        bool line=true;
        for (int x=0;x<7*cw;x++)
            if (((row[3*ch*w+x]&0xffffff)==0xff00ff)!=(x>=cw && x<6*cw)) line=false;
        url|=line;
    }
    for (int y=0;y<6;y++) for (int x=0;x<=10;x++) {
        uint32_t rgb=pixels[(ch+y)*w+x]&0xffffff;
        if (x<8 ? rgb!=0xff0000 : x<10 ? rgb!=0x123456 : rgb==0x123456) image=false;
    }
    for (int x=0;x<7*cw;x++) {
        bool inside=x>=cw && x<6*cw;
        if (inside && (pixels[2*ch*w+x]&0xffffff)!=0x3c5064) selection=false;
        if (((pixels[(3*ch-1)*w+x]&0xffffff)==0x102040)!=inside) selection=false;
    }
    check(block && clear,"compressed block ends inside its cell");
    check(accent && sized && repeat,"REP preserves accent and sized text pixels");
    check(image && (pixels[(ch+6)*w]&0xffffff)!=0xff0000,"Sixel colored area and background bounds");
    check(selection,"interior rectangle selects entire dim overline and background");
    check(url,"URL underline spans exactly the compressed composition");
    frame.unicode_input=(termole_unicode_input){0x41,4,1};
    termole_gdi_paint_client(r,dc,&frame,1,w,h);
    GdiFlush();
    check((pixels[0]&0xffffff)==style.search_bg[0] &&
          (pixels[(h-1)*w]&0xffffff)!=style.search_bg[0],"Unicode box avoids the selection");
    /* Clear the selection before testing the bottom-aligned Unicode box.
       An overlapping selection intentionally moves it to the top. */
    for (int i=0;i<48;i++) cells[i].selected=0;
    for (int miss=0;miss<2;miss++) {
        frame.unicode_input=(termole_unicode_input){miss ? 0xd800 : 0x41,4,1};
        termole_gdi_paint_client(r,dc,&frame,1,w,h);
        GdiFlush();
        bool ink=false;
        for (int i=(h-ch)*w;i<h*w;i++) if ((pixels[i]&0xff00)>0x6400) ink=true;
        check(ink && (pixels[(h-1)*w]&0xffffff)==style.search_bg[miss],"Unicode valid and invalid overlay");
    }
done:
    if (old) SelectObject(dc,old);
    if (bitmap) DeleteObject(bitmap);
    if (dc) DeleteDC(dc);
    if (vt) termole_vt_free(vt);
    if (r) termole_gdi_destroy(r);
}

static void recovery_probe(void)
{
    HWND window=CreateWindowExW(WS_EX_TOOLWINDOW,L"STATIC",L"recovery",WS_POPUP,
                                0,0,160,84,NULL,NULL,GetModuleHandleW(NULL),NULL);
    HDC dc=CreateCompatibleDC(NULL);
    BITMAPINFO info={0};
    info.bmiHeader=(BITMAPINFOHEADER){.biSize=sizeof(BITMAPINFOHEADER),.biWidth=320,.biHeight=-126,
                                       .biPlanes=1,.biBitCount=32};
    uint32_t *pixels=NULL;
    HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,(void **)&pixels,NULL,0);
    HGDIOBJ previous=bitmap ? SelectObject(dc,bitmap) : NULL;
    termole_face_sizes sizes={.surface_depth=8};
    termole_gdi_renderer *r=termole_gdi_create_sized(L"Consolas",16,0,&sizes,(termole_zoom){0},96);
    ID3D11Texture2D *held=NULL;
    check(window && previous && r,"offscreen recovery setup");
    if (!window || !previous || !r) goto done;
    termole_gdi_colors(r,0xffffff,0x102040);
    termole_cell cells[48]={0};
    for (int i=0;i<48;i++) {
        cells[i].width=1;
        cells[i].background_is_default=1;
        cells[i].foreground=0xff0000;
    }
    cells[13].codepoint_count=1;
    cells[13].codepoints[0]='A';
    termole_frame frame={.columns=12,.rows=4,.cells=cells};
    win_surface *surface=termole_gdi_surface(r);
    if (!win_surface_draw(surface,window,pixels,160,84,8,1,D3D_DRIVER_TYPE_WARP)) {
        check(0,"prime WARP recovery chain");
        goto done;
    }
    IDXGISwapChain *chain=surface->chain;
    termole_gdi_present(r,window,dc,&frame,1,160,84);
    if (!surface->synced)
        check(GetPixel(dc,159,83)==RGB(16,32,64),"occluded WARP frame fills the DC before replay");
    check(surface->chain==chain && termole_gdi_replay(r,dc,160,84) &&
          GetPixel(dc,0,0)==RGB(16,32,64),"WARP base frame can be replayed");
    if (surface->chain!=chain || FAILED(IDXGISwapChain_GetBuffer(chain,0,&IID_ID3D11Texture2D,(void **)&held))) {
        check(0,"retain current back buffer");
        goto done;
    }
    SetWindowPos(window,NULL,0,0,240,126,SWP_NOZORDER|SWP_NOACTIVATE);
    termole_gdi_present(r,window,dc,&frame,1,240,126);
    check(surface->failed && !surface->chain && !surface->upload && !surface->device &&
          !surface->context && GetPixel(dc,239,125)==RGB(16,32,64),"resize failure replays the new full frame");
    ID3D11Texture2D_Release(held);
    held=NULL;
    background_effect half={.specified=true,.alpha=0.5f};
    int widths[]={180,320,160};
    for (int i=0;i<3;i++) {
        int width=widths[i];
        SetWindowPos(window,NULL,0,0,width,96,SWP_NOZORDER|SWP_NOACTIVATE);
        termole_gdi_effect(r,i ? NULL : &half);
        frame.flash_argb=0;
        termole_gdi_present(r,window,dc,&frame,1,width,96);
        COLORREF paper=i ? RGB(16,32,64) : RGB(8,16,32);
        check(GetPixel(dc,0,0)==paper && GetPixel(dc,width-1,95)==paper,
              "software resize covers both corners with current opacity");
        frame.flash_argb=0xff405020;
        termole_gdi_present(r,window,dc,&frame,1,width,96);
        check(surface->failed && !surface->chain && GetPixel(dc,0,0)==RGB(64,80,32),
              "software flash survives transparency and resize");
    }
done:
    if (held) ID3D11Texture2D_Release(held);
    if (r) termole_gdi_destroy(r);
    if (previous) SelectObject(dc,previous);
    if (bitmap) DeleteObject(bitmap);
    if (dc) DeleteDC(dc);
    if (window) DestroyWindow(window);
}

static void surface_probe(void)
{
    HWND window=CreateWindowExW(WS_EX_TOOLWINDOW,L"STATIC",L"depth",WS_POPUP,0,0,160,84,NULL,NULL,GetModuleHandleW(NULL),NULL);
    check(window!=NULL,"offscreen depth window");
    if (!window) return;
    unsigned depths[]={8,10,16};
    uint32_t pixels[180*96]={0xff0000};
    win_surface s={0};
    for (int i=0;i<3;++i) {
        for (int j=0;j<2;++j) {
            int w=j ? 180 : 160,h=j ? 96 : 84;
            pixels[w*h-1]=255;
            bool rendered=win_surface_draw(&s,window,pixels,w,h,depths[i],4,D3D_DRIVER_TYPE_WARP);
            printf("WARP %u-bit %dx%d\n",depths[i],w,h);
            check(rendered && read_surface(&s,depths[i]),"swap chain format, dimensions and pixel readback");
        }
    }
    ID3D11Texture2D *held=NULL;
    for (unsigned depth=10;depth<=16;depth+=6) {
        bool ready=win_surface_draw(&s,window,pixels,160,84,depth,4,D3D_DRIVER_TYPE_WARP);
        if (!ready || FAILED(IDXGISwapChain_GetBuffer(s.chain,0,&IID_ID3D11Texture2D,(void **)&held))) {
            check(0,"retain high precision texture");
            break;
        }
        check(win_surface_draw(&s,window,pixels,180,96,depth,4,D3D_DRIVER_TYPE_WARP) &&
              read_surface(&s,depth),"retained buffer preserves precision on a fresh swap chain");
        ID3D11Texture2D_Release(held);
        held=NULL;
    }
    check(win_surface_draw(&s,window,pixels,180,96,8,4,D3D_DRIVER_TYPE_WARP),"8-bit fallback setup");
    if (s.chain && SUCCEEDED(IDXGISwapChain_GetBuffer(s.chain,0,&IID_ID3D11Texture2D,(void **)&held))) {
        check(!win_surface_draw(&s,window,pixels,160,84,8,4,D3D_DRIVER_TYPE_WARP) &&
              s.failed && !s.chain && !s.upload,"retained texture forces safe resize fallback");
        ID3D11Texture2D_Release(held);
    } else check(0,"retain texture across resize");
    win_surface_close(&s);
    DestroyWindow(window);
}

static bool feature_probe(bool mono)
{
    HDC screen=GetDC(NULL),dc=CreateCompatibleDC(screen);
    HBITMAP bitmap=CreateCompatibleBitmap(screen,240,80);
    HGDIOBJ previous=SelectObject(dc,bitmap);
    bool ok=true;
    uint64_t hashes[2]={0};
    for (int mode=0;mode<2;++mode) {
        startup_config cfg;
        char spec[256];
        snprintf(spec,sizeof spec,"return {font='Calibri:pixelsize=36:fontfeatures=onum=%d:antialias=%s,Consolas:fontfeatures=ss01:fontfeatures=cv06=1'}",mode,mono ? "false" : "true");
        if (!config_lua_text(spec,&cfg)) { ok=false; break; }
        termole_gdi_renderer *r=termole_gdi_create_sized(L"Calibri,Consolas",36,0,&cfg.face_sizes,(termole_zoom){0},96);
        if (!r) { ok=false; break; }
        for (unsigned s=0;s<4;++s) {
            termole_face request;
            if (!termole_gdi_face(r,s,1,NULL,&request) || request.feature_count!=2 ||
                request.features[1].tag!=0x36307663 || request.features[1].value!=1) ok=false;
        }
        termole_cell cells[10]={0};
        for (int i=0;i<10;++i) cells[i]=(termole_cell){.width=1,.codepoint_count=1,
            .codepoints={'0'+i},.foreground=0xffffff,.background=0};
        termole_frame frame={.columns=10,.rows=1,.cells=cells};
        termole_gdi_paint_client(r,dc,&frame,0,240,80);
        unsigned ink=0;
        for (int y=0;y<80;++y) for (int x=0;x<240;++x) {
            COLORREF pixel=GetPixel(dc,x,y);
            hashes[mode]=hashes[mode]*16777619u+pixel;
            ink+=GetRValue(pixel);
        }
        if (ink<=255) ok=false;
        termole_gdi_destroy(r);
    }
    SelectObject(dc,previous);
    DeleteObject(bitmap);
    DeleteDC(dc);
    ReleaseDC(NULL,screen);
    printf("Calibri onum hashes %llu %llu\n",(unsigned long long)hashes[0],(unsigned long long)hashes[1]);
    return ok && hashes[0]!=hashes[1];
}

static bool strike_probe(void)
{
    HDC screen=GetDC(NULL),dc=CreateCompatibleDC(screen);
    HBITMAP bitmap=CreateCompatibleBitmap(screen,32,24);
    HGDIOBJ previous=SelectObject(dc,bitmap);
    COLORREF nearest[32*24]={0};
    int changed=0;
    bool ok=true;
    for (int mode=0;mode<2;++mode) {
        startup_config cfg;
        if (!config_lua_text(mode ? "return { tweak = { scaling_filter = 'lanczos3' } }" :
                                    "return { tweak = { scaling_filter = 'nearest' } }",&cfg)) { ok=false; break; }
        /* Exercise the glyph cache on both passes, not just retained rows. */
        cfg.face_sizes.damage_whole_window=1;
        termole_gdi_renderer *r=termole_gdi_create_sized(L"Calibri",10,0,&cfg.face_sizes,(termole_zoom){0},96);
        if (!r) { ok=false; break; }
        termole_gdi_colors(r,0xffffff,0x0000ff);
        termole_cell cell={.width=2,.codepoint_count=1,.codepoints={'A'},.background=0x0000ff};
        termole_cell cells[2]={cell,{.continuation=1}};
        termole_frame frame={.columns=2,.rows=1,.cells=cells};
        for (int i=0;i<7;++i) {
            cells[0].foreground=i ? (256-i)<<8 : 0xff0000;
            unsigned sum=0;
            for (int pass=0;pass<2;++pass) {
                cells[0].codepoints[0]='A';
                termole_gdi_paint_client(r,dc,&frame,0,32,24);
                cells[0].codepoints[0]='Z';
                unsigned ink=0;
                for (int y=0;y<24;++y) for (int x=0;x<32;++x) {
                    COLORREF pixel=GetPixel(dc,x,y);
                    if (!i && !pass) {
                        if (mode) changed+=nearest[y*32+x]!=pixel;
                        else nearest[y*32+x]=pixel;
                    }
                    if (i && GetRValue(pixel)) ok=false;
                    ink+=i ? GetGValue(pixel) : GetRValue(pixel);
                }
                if (ink<=255 || (pass && ink!=sum) || GetPixel(dc,31,23)!=RGB(0,0,255)) ok=false;
                sum=ink;
            }
        }
        termole_gdi_destroy(r);
    }
    SelectObject(dc,previous);
    DeleteObject(bitmap);
    DeleteDC(dc);
    ReleaseDC(NULL,screen);
    return ok && changed>0;
}

static void fractional_ink(void)
{
    /* Hinting can snap adjacent em sizes to the same pixels. Compare each
       result against a direct natural glyph run at the requested size. */
    termole_cell cell={.width=1,.codepoint_count=1,.codepoints={'S'},.foreground=0xe5c07b,.background=0x282c34};
    termole_frame frame={.columns=1,.rows=1,.cells=&cell};
    HDC screen=GetDC(NULL),dc=CreateCompatibleDC(screen);
    HBITMAP bitmap=CreateCompatibleBitmap(screen,64,64);
    HGDIOBJ previous=SelectObject(dc,bitmap);
    IDWriteFactory *factory=NULL;
    IDWriteGdiInterop *interop=NULL;
    ID2D1Factory *draw=NULL;
    ID2D1DCRenderTarget *surface=NULL;
    ID2D1SolidColorBrush *brush=NULL;
    D2D1_RENDER_TARGET_PROPERTIES props={.type=D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        .pixelFormat={DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE},.dpiX=96,.dpiY=96};
    D2D1_COLOR_F black={0,0,0,1};
    IDWriteBitmapRenderTarget *target=NULL;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,&IID_IDWriteFactory,(IUnknown **)&factory)) ||
        FAILED(IDWriteFactory_GetGdiInterop(factory,&interop)) ||
        FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,&IID_ID2D1Factory,NULL,(void**)&draw)) ||
        FAILED(ID2D1Factory_CreateDCRenderTarget(draw,&props,&surface)) ||
        FAILED(ID2D1DCRenderTarget_CreateSolidColorBrush(surface,&black,NULL,&brush)) ||
        FAILED(IDWriteGdiInterop_CreateBitmapRenderTarget(interop,NULL,64,64,&target)) ||
        FAILED(IDWriteBitmapRenderTarget_SetPixelsPerDip(target,1))) {
        check(0,"DirectWrite reference target");
        goto done;
    }
    for (int i=0;i<3;++i) {
        FLOAT em=i ? 24.375f : 24;
        termole_gdi_renderer *r=termole_gdi_create(L"Consolas",em,0);
        check(r!=NULL,"fractional renderer");
        if (!r) break;
        int w=(int)termole_gdi_cell_width(r),h=(int)termole_gdi_cell_height(r);
        HDC ref=IDWriteBitmapRenderTarget_GetMemoryDC(target);
        RECT bounds={0,0,64,64};
        check(SUCCEEDED(ID2D1DCRenderTarget_BindDC(surface,ref,&bounds)),"bind reference surface");
        IDWriteFontFace *face=NULL;
        HGDIOBJ old=SelectObject(dc,termole_gdi_face(r,0,0,NULL,NULL));
        HRESULT result=IDWriteGdiInterop_CreateFontFaceFromHdc(interop,dc,&face);
        SelectObject(dc,old);
        UINT16 index=0;
        UINT32 cp=cell.codepoints[0]=i==2 ? 0xf120 : 'S';
        FLOAT advance=(FLOAT)w;
        DWRITE_GLYPH_OFFSET offset={0};
        DWRITE_GLYPH_RUN run={face,em,1,&index,&advance,&offset,FALSE,0};
        bool ready=SUCCEEDED(result) && SUCCEEDED(IDWriteFontFace_GetGlyphIndices(face,&cp,1,&index));
        check(ready,"reference glyph");
        const uint32_t pairs[][2]={{0xe5c07b,0x282c34},{0xffffff,0x282c34},
                                   {0xffffff,0x325087},{0xe5c07b,0x282c34}};
        for (int j=0;ready && j<4;j++) {
            uint32_t fg=cell.foreground=pairs[j][0],bg=cell.background=pairs[j][1];
            termole_gdi_paint_client(r,dc,&frame,0,64,64);
            D2D1_COLOR_F ink={(fg>>16)/255.f,((fg>>8)&255)/255.f,(fg&255)/255.f,1};
            D2D1_COLOR_F paper={(bg>>16)/255.f,((bg>>8)&255)/255.f,(bg&255)/255.f,1};
            D2D1_POINT_2F start={0,termole_gdi_baseline(r)};
            ID2D1DCRenderTarget_BeginDraw(surface);
            ID2D1DCRenderTarget_Clear(surface,&paper);
            ID2D1SolidColorBrush_SetColor(brush,&ink);
            ID2D1DCRenderTarget_DrawGlyphRun(surface,start,&run,(ID2D1Brush*)brush,DWRITE_MEASURING_MODE_NATURAL);
            bool same=SUCCEEDED(ID2D1DCRenderTarget_EndDraw(surface,NULL,NULL)) && GdiFlush();
            int drawn=0;
            for (int y=0;y<h;++y) for (int x=0;x<w;++x) {
                COLORREF pixel=GetPixel(dc,x,y);
                drawn+=pixel!=RGB(bg>>16,(bg>>8)&255,bg&255);
                if (pixel!=GetPixel(ref,x,y)) same=false;
            }
            check(same && drawn,"colored edges match independent Direct2D glyph run");
        }
        if (face) IDWriteFontFace_Release(face);
        if (i==0) {
            IDWriteTextFormat *format=NULL;
            HRESULT hr=IDWriteFactory_CreateTextFormat(factory,L"Segoe UI Emoji",NULL,
                DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,
                em,L"en-us",&format);
            if (SUCCEEDED(hr)) hr=IDWriteTextFormat_SetWordWrapping(format,DWRITE_WORD_WRAPPING_NO_WRAP);
            if (SUCCEEDED(hr)) hr=IDWriteTextFormat_SetLineSpacing(format,DWRITE_LINE_SPACING_METHOD_UNIFORM,
                (FLOAT)h,termole_gdi_baseline(r));
            check(SUCCEEDED(hr),"reference emoji format");
            termole_cell cells[2]={{.width=2,.foreground=0xffffff},{.continuation=1}};
            termole_frame emoji={.columns=2,.rows=1,.cells=cells};
            D2D1_RECT_F rect={0,0,2*w,h};
            const WCHAR *texts[]={L"\U0001f600",L"\u2764\ufe0f",L"\U0001f600",L"\U0001f600"};
            for (int j=0;SUCCEEDED(hr) && j<4;j++) {
                cells[0].codepoints[0]=j==1 ? 0x2764 : 0x1f600;
                cells[0].codepoints[1]=0xfe0f;
                cells[0].codepoint_count=j==1 ? 2 : 1;
                uint32_t bg=cells[0].background=j==2 ? 0x325087 : 0x282c34;
                termole_gdi_paint_client(r,dc,&emoji,0,64,64);
                D2D1_COLOR_F paper={(bg>>16)/255.f,((bg>>8)&255)/255.f,(bg&255)/255.f,1};
                D2D1_COLOR_F white={1,1,1,1};
                ID2D1DCRenderTarget_BeginDraw(surface);
                ID2D1DCRenderTarget_Clear(surface,&paper);
                ID2D1SolidColorBrush_SetColor(brush,&white);
                ID2D1DCRenderTarget_DrawText(surface,texts[j],2,format,&rect,(ID2D1Brush*)brush,
                    D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT,DWRITE_MEASURING_MODE_NATURAL);
                bool same=SUCCEEDED(ID2D1DCRenderTarget_EndDraw(surface,NULL,NULL)) && GdiFlush();
                int colored=0;
                for (int y=0;y<h;y++) for (int x=0;x<2*w;x++) {
                    COLORREF pixel=GetPixel(dc,x,y);
                    if (pixel!=GetPixel(ref,x,y)) same=false;
                    colored+=GetRValue(pixel)>GetBValue(pixel)+40;
                }
                check(same && colored,"native emoji, variation selector and background match Direct2D");
            }
            if (format) IDWriteTextFormat_Release(format);
        }
        termole_gdi_destroy(r);
    }
done:
    if (target) IDWriteBitmapRenderTarget_Release(target);
    if (brush) ID2D1SolidColorBrush_Release(brush);
    if (surface) ID2D1DCRenderTarget_Release(surface);
    if (draw) ID2D1Factory_Release(draw);
    if (interop) IDWriteGdiInterop_Release(interop);
    if (factory) IDWriteFactory_Release(factory);
    SelectObject(dc,previous);
    DeleteObject(bitmap);
    DeleteDC(dc);
    ReleaseDC(NULL,screen);
}

static void caption_search_anchor(void)
{
    termole_gdi_renderer *r=termole_gdi_create(L"Consolas",16,0);
    check(r!=NULL,"search renderer");
    if (!r) return;
    HDC dc=CreateCompatibleDC(NULL);
    HBITMAP bitmap=CreateBitmap(180,51,1,32,NULL);
    HGDIOBJ old=SelectObject(dc,bitmap);
    termole_find find={.active=true,.query="Find ",.cursor=5,.length=5};
    termole_cell cells[2]={{0}};
    termole_frame frame={.cells=cells,.columns=1,.rows=2,.find=&find};
    termole_style style={.pad_x=8,.pad_y=8};
    termole_gdi_style(r,&style);
    termole_gdi_border(r,(grid_border){.width=3,.open_top=true});
    POINT top={0},bottom={0};
    cells[1].selected=1;
    termole_gdi_paint_client(r,dc,&frame,1,180,51);
    check(termole_gdi_search_anchor(r,&top) && top.y>=0,"search anchor below caption");
    cells[1].selected=0;
    termole_gdi_paint_client(r,dc,&frame,1,180,51);
    check(termole_gdi_search_anchor(r,&bottom) && bottom.y>top.y,"search anchor moves below match");
    termole_gdi_paint_client(r,dc,&frame,1,180,3);
    check(!termole_gdi_search_anchor(r,&bottom),"no stale search anchor under caption");
    SelectObject(dc,old);
    DeleteObject(bitmap);
    DeleteDC(dc);
    termole_gdi_destroy(r);
}

static void caption_families(void)
{
    startup_config cfg;
    window_caption bar={0};
    HDC dc=CreateCompatibleDC(NULL);
    check(config_lua_text("return { main = { font = 'Consolas:pixelsize=24, Segoe UI:pixelsize=16' }, csd = { size = 26, font = 'TermenMissingCaption' } }",&cfg),"caption fallback config");
    for (int zoom=1;zoom<=2;zoom++) {
        cfg.zoom.factor=zoom;
        caption_configure(&bar,&cfg);
        check(caption_font(dc,&bar,cfg.layout.caption,L"Test") && bar.count==2 &&
              termole_face_em(&cfg.face_sizes,0,cfg.zoom,96,0)==24*zoom,"caption fallback list and grid zoom");
        for (int i=0;i<bar.count;i++) {
            LOGFONTW lf={0};
            check(GetObjectW(bar.fonts[i],sizeof lf,&lf) && lf.lfHeight==-13,"caption ignores grid zoom");
        }
    }
    check(config_lua_text("return { csd = { size = 20, font = 'Missing:size=20, Segoe UI:pixelsize=48:weight=bold' } }",&cfg),
          "explicit caption fallback");
    caption_configure(&bar,&cfg);
    grid_layout scaled;
    LOGFONTW face={0};
    check(grid_scale(cfg.layout,144,&scaled) && caption_font(dc,&bar,scaled.caption,L"Test") &&
          bar.count==1 && GetObjectW(bar.fonts[0],sizeof face,&face) && face.lfHeight==-15 &&
          face.lfWeight==700 && !_wcsicmp(face.lfFaceName,L"Segoe UI"),"caption weight and DPI");
    scaled.hide_maximized=true;
    check(grid_active(scaled,false,true).caption==0 && grid_active(scaled,true,false).caption==0,
          "caption hidden when maximized or fullscreen");
    check(config_lua_text("return { csd = { size = 0, border_width = 2 } }",&cfg) && grid_scale(cfg.layout,144,&scaled) &&
          !scaled.caption && scaled.border.width==3,"zero caption leaves scaled border");
    caption_release(&bar);
    DeleteDC(dc);
}

static void presentation_variants(termole_gdi_renderer *font, HDC dc)
{
    const int cw=(int)termole_gdi_cell_width(font), ch=(int)termole_gdi_cell_height(font);
    termole_gdi_colors(font,0xffffff,0);
    for (unsigned style=0;style<4;style++) {
        termole_cell cells[14]={0};
        termole_frame frame={.cells=cells,.columns=14,.rows=1};
        for (int pair=0;pair<2;pair++) {
            termole_cell *row=cells+7*pair;
            row[0]=(termole_cell){.codepoints={0xa9,0xfe0e},.codepoint_count=2,.width=1};
            row[2]=(termole_cell){.codepoints={0xa9,0xfe0f},.codepoint_count=2,.width=2};
            row[4]=(termole_cell){.codepoints={0x1f469,0x1f3fd,0x200d,0x1f4bb},.codepoint_count=4,.width=2};
            row[3].continuation=row[5].continuation=1;
            for (int i=0;i<7;i++) {
                row[i].attributes=(style&1 ? TERMOLE_CELL_BOLD : 0) | (style&2 ? TERMOLE_CELL_ITALIC : 0);
                row[i].foreground=pair ? 0xff00ff : 0xffffff;
            }
        }
        termole_gdi_paint(font,dc,&frame,0);
        int changed[3]={0}, ink[3]={0};
        for (int y=0;y<ch;y++) for (int x=0;x<6*cw;x++) {
            int glyph=x/(2*cw);
            COLORREF a=GetPixel(dc,x,y), b=GetPixel(dc,x+7*cw,y);
            ink[glyph]+=a!=CLR_INVALID && a!=RGB(0,0,0);
            changed[glyph]+=a!=b;
        }
        check(ink[0] && changed[0],"VS15 copyright follows foreground");
        check(ink[1] && !changed[1],"VS16 copyright keeps color layers");
        check(ink[2] && !changed[2],"skin tone ZWJ emoji keeps color layers");
    }
}

static void incremental_rows(void)
{
    enum { width=144,height=120 };
    termole_gdi_renderer *r=termole_gdi_create(L"Consolas",16,0);
    HDC dc=CreateCompatibleDC(NULL);
    BITMAPINFO info={0};
    info.bmiHeader=(BITMAPINFOHEADER){.biSize=sizeof(BITMAPINFOHEADER),.biWidth=width,.biHeight=-height,
                                       .biPlanes=1,.biBitCount=32};
    uint32_t *pixels=NULL;
    HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,(void **)&pixels,NULL,0);
    HGDIOBJ old=bitmap ? SelectObject(dc,bitmap) : NULL;
    if (!r || !old) {
        check(false,"GDI damage fixture");
        goto done;
    }
    termole_cell cells[5*8]={0};
    for (int i=0;i<40;i++)
        cells[i]=(termole_cell){.width=1,.codepoint_count=1,.codepoints={'a'+i%26},
            .background=0x224466,.foreground=0xffffff};
    termole_frame frame={.columns=8,.rows=5,.cells=cells};
    termole_gdi_present(r,NULL,dc,&frame,1,width,height);
    GdiFlush();
    uint32_t before=pixels[0];
    pixels[0]=0xff00ff00;
    termole_gdi_update(r,NULL,dc,&frame,1,width,height);
    GdiFlush();
    check(pixels[0]==0xff00ff00,"unchanged GDI frame skips transfer");
    cells[18].background=0xff6600;
    frame.cursor_visible=1;
    frame.cursor_row=2;
    frame.cursor_column=3;
    termole_gdi_update(r,NULL,dc,&frame,1,width,height);
    GdiFlush();
    check(pixels[0]==0xff00ff00,"middle-row GDI upload preserves neighboring pixels");
    pixels[0]=before;
    uint32_t partial[width*height];
    memcpy(partial,pixels,sizeof partial);
    memset(pixels,0,sizeof partial);
    check(termole_gdi_replay(r,dc,width,height) && GdiFlush() &&
          !memcmp(partial,pixels,sizeof partial),"GDI damage matches full replay after exposure");
    frame.cursor_row=4;
    cells[27].selected=1;
    termole_gdi_update(r,NULL,dc,&frame,1,width,height);
    GdiFlush();
    memcpy(partial,pixels,sizeof partial);
    termole_gdi_destroy(r);
    r=termole_gdi_create(L"Consolas",16,0);
    memset(pixels,0,sizeof partial);
    termole_gdi_present(r,NULL,dc,&frame,1,width,height);
    check(r && GdiFlush() && !memcmp(partial,pixels,sizeof partial),
          "selection and moved cursor match a fresh full render");
#ifdef TERMOLE_GPU_GLYPHS
    // A hidden swap chain can be occluded. In that case the DC must already
    // contain the full frame, before a print request asks for it again.
    HWND window=CreateWindowExW(WS_EX_TOOLWINDOW,L"STATIC",L"deferred replay",WS_POPUP,
                                0,0,width,height,NULL,NULL,GetModuleHandleW(NULL),NULL);
    check(r && window,"deferred replay setup");
    if (r && window) {
        win_surface *s=termole_gdi_surface(r);
        int ch=(int)termole_gdi_cell_height(r);
        termole_gdi_colors(r,0xffffff,0x102040);
        for (int i=0;i<40;i++) cells[i]=(termole_cell){.width=1,.background_is_default=1};
        cells[18]=(termole_cell){.width=1,.codepoint_count=1,.codepoints={'F'},
                                 .foreground=0xffffff,.background_is_default=1};
        frame.rows=3;
        frame.cursor_visible=0;
        termole_gdi_present(r,window,dc,&frame,1,width,height);
        check(termole_gdi_replay(r,dc,width,height) && GdiFlush(),"initial glyph replay");
        memset(pixels,0,sizeof partial);
        cells[8].background_is_default=0;
        cells[8].background=0xa0b0c0;
        termole_gdi_update(r,window,dc,&frame,1,width,height);
        if (!s->synced)
            check(GetPixel(dc,0,ch)==RGB(160,176,192) && GetPixel(dc,width-1,height-1)==RGB(16,32,64),
                  "glyph fallback repaints unchanged padding and the dirty row");
        check(termole_gdi_replay(r,dc,width,height) && GdiFlush(),"updated glyph replay");
        memcpy(partial,pixels,sizeof partial);
        memset(pixels,0,sizeof partial);
        cells[8].background=0; // The retained frame must not borrow the caller's cells.
        cells[18].codepoints[0]='W';
        check(!termole_gdi_replay(r,dc,width-1,height) && termole_gdi_replay(r,dc,width,height) &&
              GdiFlush() && !memcmp(partial,pixels,sizeof partial) &&
              GetPixel(dc,0,ch)==RGB(160,176,192),"offscreen replay retains the previous glyph and updated paper");
        termole_gdi_precision(r,10,false);
        memset(pixels,0,sizeof partial);
        termole_gdi_present(r,NULL,dc,NULL,0,width,height);
        check(GetPixel(dc,0,ch)==RGB(160,176,192) && GetPixel(dc,width-1,height-1)==RGB(16,32,64),
              "frame-less replay survives a change of swap-chain precision");
        termole_gdi_precision(r,0,false);
        frame.flash_argb=0xff405020;
        termole_gdi_update(r,window,dc,&frame,1,width,height);
        check(!s->synced && GetPixel(dc,0,0)==RGB(64,80,32) && GetPixel(dc,width-1,height-1)==RGB(64,80,32),
              "unsupported flash restores the entire software image");
    }
    if (window) DestroyWindow(window);
#endif
done:
    if (old) SelectObject(dc,old);
    if (bitmap) DeleteObject(bitmap);
    if (dc) DeleteDC(dc);
    if (r) termole_gdi_destroy(r);
}

int main(int argc, char **argv)
{
    {
        POINT client={99,262},dc={108,300};
        RECT full={-9,-38,1803,788};
        POINT origin=gdi_capture_origin(full,client,dc,1812,826);
        check(origin.x==-9 && origin.y==-38,"redirected child capture includes parent frame");
        origin=gdi_capture_origin(full,client,client,1812,826);
        check(!origin.x && !origin.y,"preserve caller clip without DC displacement");
        full.bottom--;
        origin=gdi_capture_origin(full,client,dc,1812,826);
        check(!origin.x && !origin.y,"preserve partial clip");
    }
    if (argc==2 && !strcmp(argv[1],"desktop-fonts")) {
        HDESK input=OpenInputDesktop(0,FALSE,DESKTOP_READOBJECTS);
        if (!input) {
            fprintf(stderr,"input desktop unavailable: %lu\n",GetLastError());
            return 77;
        }
        CloseDesktop(input);
        SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        wchar_t cls[80]={0};
        GetClassNameW(WindowFromPoint((POINT){50,50}),cls,80);
        if (!wcscmp(cls,L"LockScreenBackstopFrame")) {
            fprintf(stderr,"lock screen covers font window\n");
            return 77;
        }
        desktop_fonts=true;
        warp_scene(8);
        return failures!=0;
    }
    incremental_rows();
    caption_search_anchor();
    caption_families();
    variants();
    fractional_grid();
    fractional_ink();
    surface_probe();
    warp_scene(8);
    warp_scene(10);
    warp_scene(16);
    warp_scene(0);
    recovery_probe();
    alpha_coverage_probe();
    composition_probe(0);
    composition_probe(1);
    check(feature_probe(true),"Aliased OpenType figures");
    check(feature_probe(false),"OpenType old-style figures and per-face features");
    check(strike_probe(),"Calibri bitmap scaling, recoloring and repeated draws");
    check(width_warning_probe(),"proportional font warning and opt-out");
    check(timer_probe(),"frame timer at the top right");
    check(overflow_probe(),"right overhang, explicit clipping, wide glyph and grid edge");
    check(gamma_probe(),"linear edge blending on black and white");
    check(font_geometry_probe(),"DPI glyph origins and decoration pixels");
    startup_config geometry;
    check(config_lua_text("return { main = { font = 'Consolas:pixelsize=20', line_height = '32px', letter_spacing = '3px' } }",&geometry),
          "custom geometry");
    termole_gdi_renderer *base_font=termole_gdi_create(L"Consolas",20,0);
    termole_gdi_renderer *spaced_font=termole_gdi_create_sized(L"Consolas",20,0,&geometry.face_sizes,(termole_zoom){0},96);
    check(base_font && spaced_font && termole_gdi_cell_width(spaced_font)==termole_gdi_cell_width(base_font)+3 &&
          termole_gdi_cell_height(spaced_font)==32,"GDI spacing and explicit line height");
    termole_gdi_destroy(base_font);
    termole_gdi_destroy(spaced_font);
    termole_vt* vt = NULL;
    if (termole_vt_create(20, 4, &vt) != TERMOLE_CORE_OK || !vt) {
        fprintf(stderr, "FAIL: create terminal\n");
        return 1;
    }
    const char* text = "Hi C GUI";
    check(termole_vt_feed(vt, text, strlen(text)) == TERMOLE_CORE_OK, "feed text");
    const termole_frame* frame = NULL;
    check(termole_vt_frame(vt, &frame) == TERMOLE_CORE_OK && frame != NULL, "frame");

    termole_face_sizes sizes={.lists={{.individual=1,.faces={{.points=12},{.pixels=18},{.points=9}}}},.dpi_aware=1};
    for (int pass=0;pass<4;++pass) {
        sizes.lists[0].faces[1].pixels=pass<2 ? 18 : 14;
        termole_zoom zoom={.pixels=pass==1 || pass==2 ? 2 : 0};
        termole_gdi_renderer *actual=termole_gdi_create_sized(L"TermenMissingFont,Consolas,Courier New",
            32,0,&sizes,zoom,192);
        termole_gdi_renderer *expected=termole_gdi_create(L"Consolas",sizes.lists[0].faces[1].pixels+zoom.pixels,0);
        check(actual && expected && termole_gdi_cell_width(actual)==termole_gdi_cell_width(expected) &&
              termole_gdi_cell_height(actual)==termole_gdi_cell_height(expected) &&
              termole_face_em(&sizes,2,zoom,192,32)==24+zoom.pixels,"missing primary preserves face size and zoom");
        termole_gdi_destroy(actual);
        termole_gdi_destroy(expected);
    }
    termole_gdi_renderer* renderer = termole_gdi_create(L"Consolas", 20, 0);
    check(renderer != NULL, "create GDI renderer");
    if (!renderer) {
        termole_vt_free(vt);
        return 1;
    }
    check(termole_gdi_cell_width(renderer) > 1.0f, "cell width");
    check(termole_gdi_cell_height(renderer) > 1.0f, "cell height");

    termole_gdi_renderer *chain = termole_gdi_create(
        L"TermenMissingFont, Consolas, Microsoft YaHei, Segoe UI Emoji", 20, 0);
    check(chain != NULL, "create fallback chain");
    if (!chain) return 1;
    for (unsigned s = 0; s < 4; ++s) {
        termole_cell cluster = {.codepoints={'e',0x301,0x200c,0x200d,0xfe0f,0xe0061,0xe0100},.codepoint_count=7};
        check(!wcscmp(termole_gdi_cluster_family(chain,&cluster,s),L"Consolas"),"combining marks and controls");
        cluster.codepoints[0]='1';
        cluster.codepoints[1]=0x1f600;
        check(!wcscmp(termole_gdi_cluster_family(chain,&cluster,s),L"Segoe UI Emoji"),"full cluster coverage");
        cluster.codepoints[1]=0x10ffff;
        check(!wcscmp(termole_gdi_cluster_family(chain,&cluster,s),L"Consolas"),"base fallback");
        check(!wcscmp(termole_gdi_family(chain, 'A', s), L"Consolas"), "first installed font");
        check(!wcscmp(termole_gdi_family(chain, 0x1f600, s), L"Segoe UI Emoji"), "emoji fallback");
    }
    LOGFONTW request = {0};
    request.lfCharSet = DEFAULT_CHARSET;
    wcscpy(request.lfFaceName, L"Microsoft YaHei");
    HDC probe = CreateCompatibleDC(NULL);
    int has_yahei = 0;
    EnumFontFamiliesExW(probe, &request, installed, (LPARAM)&has_yahei, 0);
    DeleteDC(probe);
    if (has_yahei) {
        for (unsigned s = 0; s < 4; ++s)
            check(!wcscmp(termole_gdi_family(chain, 0x4e2d, s), L"Microsoft YaHei"), "CJK fallback");
    } else fprintf(stderr, "Microsoft YaHei unavailable for CJK test\n");
    check(termole_gdi_cell_width(chain) == 11 && termole_gdi_cell_height(chain) ==
          termole_gdi_cell_height(renderer), "fallback preserves Consolas grid");
    termole_gdi_renderer *courier = termole_gdi_create(L"Courier New", 20, 0);
    check(termole_gdi_cell_width(courier) == 12, "Courier New grid");
    termole_gdi_destroy(courier);
    HDC screen = GetDC(NULL);
    HDC memory = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, 400, 160);
    HGDIOBJ previous = SelectObject(memory, bitmap);
    presentation_variants(chain,memory);
    termole_gdi_renderer *fallback=termole_gdi_create(L"TermenMissingFont",20,0);
    check(fallback && termole_gdi_cell_width(fallback)==termole_gdi_cell_width(chain) &&
          termole_gdi_cell_height(fallback)==termole_gdi_cell_height(chain),"missing family default grid");
    if (fallback) presentation_variants(fallback,memory);
    termole_gdi_destroy(fallback);
    termole_gdi_destroy(chain);

    RECT clear = { 0, 0, 400, 160 };
    HBRUSH black = CreateSolidBrush(RGB(0, 0, 0));
    FillRect(memory, &clear, black);
    DeleteObject(black);

    termole_gdi_paint(renderer, memory, frame, 1);

    int ink = 0;
    for (int y = 0; y < 160; y += 2) {
        for (int x = 0; x < 400; x += 2) {
            const COLORREF pixel = GetPixel(memory, x, y);
            if (pixel != RGB(0, 0, 0)) ++ink;
        }
    }
    check(ink > 20, "renderer paints non-background pixels");

    label_suffixes(memory);
    /* With Cascadia absent the first usable family can be proportional.
       The width of M would give YaHei a 26 px cell instead of 16 px. */
    termole_gdi_renderer *proportional = termole_gdi_create(
        L"TermenMissingFont, Microsoft YaHei, Consolas",16.0*120/72,0);
    check(proportional != NULL,"create proportional fallback chain");
    if (proportional && !wcscmp(termole_gdi_family(proportional,'0',0),L"Microsoft YaHei"))
        check(termole_gdi_cell_width(proportional)==16,"YaHei fallback uses digit advance");
    termole_gdi_destroy(proportional);
    termole_gdi_renderer *digits=termole_gdi_create(L"Arial",20,0);
    check(digits && !wcscmp(termole_gdi_family(digits,'0',0),L"Arial") &&
          termole_gdi_cell_width(digits)==11,"Arial uses digit advance rather than wide M");
    termole_gdi_destroy(digits);
    termole_gdi_renderer *configured = termole_gdi_create(
        L"Cascadia Mono, Microsoft YaHei, Segoe UI Emoji", 16.0*120/72, 0);
    check(configured != NULL, "create 16pt fallback chain at 125 percent");
    if (configured && !wcscmp(termole_gdi_family(configured,'A',0),L"Cascadia Mono"))
        check(termole_gdi_cell_width(configured)==16 && termole_gdi_cell_height(configured)==31,
              "Cascadia Mono grid matches DirectWrite at fractional em");
    if (configured && !wcscmp(termole_gdi_family(configured,'A',0),L"Cascadia Mono")) {
        termole_cell icons[2]={
            {.codepoints={0xe0b0},.codepoint_count=1,.width=1,.foreground=0xffffff},
            {.codepoints={0xf120},.codepoint_count=1,.width=1,.foreground=0xffffff}
        };
        termole_frame chart={.cells=icons,.columns=2,.rows=1};
        termole_gdi_colors(configured,0xffffff,0);
        termole_gdi_paint(configured,memory,&chart,0);
        for (int i=0;i<2;++i) {
            int pixels=0;
            for (int y=0;y<31;++y) for (int x=0;x<16;++x)
                pixels+=GetPixel(memory,i*16+x,y)!=RGB(0,0,0);
            check(pixels>0,"private-use glyphs never disappear");
            check(wcscmp(termole_gdi_family(configured,icons[i].codepoints[0],0),L"Segoe UI Symbol")!=0,
                  "implicit symbol font cannot reinterpret private-use icons");
        }
    }
    termole_gdi_destroy(configured);
    if (argc==2 && !strcmp(argv[1],"--nerd")) {
        const WCHAR *family=L"JetBrainsMono Nerd Font";
        termole_gdi_renderer *nf=termole_gdi_create(L"Consolas, JetBrainsMono Nerd Font",27,0);
        if (!nf) return 1;
        termole_cell icons[2]={
            {.codepoints={0xe0b0},.codepoint_count=1,.width=1,.foreground=0xffffff},
            {.codepoints={0xf120},.codepoint_count=1,.width=1,.foreground=0xffffff}
        };
        termole_frame chart={.cells=icons,.columns=2,.rows=1};
        termole_gdi_colors(nf,0xffffff,0);
        termole_gdi_paint(nf,memory,&chart,0);
        int width=(int)termole_gdi_cell_width(nf), height=(int)termole_gdi_cell_height(nf);
        int pixels[2]={0};
        for (int i=0;i<2;++i) {
            check(!wcscmp(termole_gdi_family(nf,icons[i].codepoints[0],0),family),"configured Nerd Font");
            for (int y=0;y<height;++y) for (int x=0;x<width;++x)
                pixels[i]+=GetPixel(memory,i*width+x,y)!=RGB(0,0,0);
        }
        printf("Nerd Font ink %d %d\n",pixels[0],pixels[1]);
        check(pixels[0] && pixels[1] && pixels[0]!=pixels[1],"distinct Powerline and terminal glyphs");
        termole_gdi_destroy(nf);
    }

    termole_gdi_renderer *large = termole_gdi_create(L"Consolas, Segoe UI Emoji", 32, 0);
    if (!large) return 1;
    termole_gdi_colors(large, 0xffffff, 0);
    termole_cell samples[8] = {0};
    termole_frame sample = {.cells = samples, .columns = 8, .rows = 1};
    for (int i = 0; i < 4; ++i) {
        termole_cell *cell = &samples[i*2];
        cell->codepoint_count = 1;
        cell->codepoints[0] = i < 2 ? 'H' : 0x1f600;
        cell->width = i < 2 ? 1 : 2;
        cell->foreground = 0xffffff;
        if (i & 1) cell->attributes = TERMOLE_CELL_BOLD;
        if (i >= 2) samples[i*2+1].continuation = 1;
    }
    int cw = (int)termole_gdi_cell_width(large), ch = (int)termole_gdi_cell_height(large);
    for (int i=4;i<=6;i+=2) {
        samples[i].attributes|=TERMOLE_CELL_BLINK|TERMOLE_CELL_UNDERLINE|TERMOLE_CELL_UNDERLINE_RGB;
        samples[i].underline_green=255;
    }
    termole_gdi_style(large,&(termole_style){.dim_amount=2});
    int reference=0;
    for (int pass=0;pass<3;++pass) {
        int gamma=pass==1;
        termole_gdi_precision(large,8,gamma);
        sample.text_dim=0;
        termole_gdi_paint(large, memory, &sample, 0);
        int coverage[2] = {0}, yellow[2] = {0};
        for (int i = 0; i < 4; ++i) for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw * samples[2*i].width; ++x) {
                COLORREF pixel = GetPixel(memory, i * 2 * cw + x, y);
                if (i < 2) coverage[i] += GetGValue(pixel);
                else if (GetRValue(pixel) > 180 && GetGValue(pixel) > 100 && GetBValue(pixel) < 100)
                    ++yellow[i-2];
            }
        printf("H coverage %d %d, emoji yellow pixels %d %d\n", coverage[0], coverage[1], yellow[0], yellow[1]);
        check(coverage[0] > 0 && coverage[1] > coverage[0], "bold H increases coverage");
        check(yellow[0] >= 4 && yellow[1] >= 4, "color emoji in regular and bold cells");
        if (pass==1) check(coverage[0]!=reference,"gamma changes regular H coverage");
        if (pass==2) check(coverage[0]==reference,"disabling gamma restores regular H coverage");
        if (!pass) reference=coverage[0];
        termole_frame rejected=sample;
        rejected.cells=NULL;
        termole_gdi_paint_client(large,memory,&rejected,0,600,600);
        check(!termole_gdi_replay(large,memory,600,600) &&
              !termole_gdi_replay(large,memory,8*cw,ch),"rejected frame clears replay dimensions");
        PatBlt(memory,0,0,8*cw,ch,BLACKNESS);
        termole_gdi_paint(large,memory,&sample,0);
        int restored=0;
        for (int y=0;y<ch;++y) for (int x=0;x<cw;++x)
            restored+=GetGValue(GetPixel(memory,x,y));
        check(restored==coverage[0] && termole_gdi_replay(large,memory,8*cw,ch),
              "retry after rejected resize restores H coverage and replay");
        sample.text_dim=1;
        termole_gdi_paint(large,memory,&sample,0);
        for (int i=4;i<=6;i+=2) {
            int green=0,other=0;
            for (int y=0;y<ch;y++) for (int x=0;x<2*cw;x++) {
                COLORREF pixel=GetPixel(memory,i*cw+x,y);
                green+=GetGValue(pixel)>0;
                other+=GetRValue(pixel)!=0 || GetBValue(pixel)!=0;
            }
            check(green && !other,"blink off hides emoji ink but preserves the green underline");
        }
    }
    sample.text_dim=0;
    startup_config emoji_sizes={0};
    check(config_lua_text("return { main = { font = 'Consolas:pixelsize=32, Segoe UI Emoji:pixelsize=12', font_bold = 'Consolas:pixelsize=32, Segoe UI Emoji:pixelsize=24' } }",&emoji_sizes),"emoji fallback sizes");
    termole_gdi_renderer *sized=termole_gdi_create_sized(L"Consolas, Segoe UI Emoji",32,0,
        &emoji_sizes.face_sizes,(termole_zoom){0},96);
    if (!sized) return 1;
    termole_gdi_colors(sized,0xffffff,0);
    samples[4].attributes=0;
    samples[6].attributes=TERMOLE_CELL_BOLD;
    termole_gdi_paint(sized,memory,&sample,0);
    int areas[2]={0},top[2]={ch,ch},left[2]={2*cw,2*cw};
    for (int i=0;i<2;i++) {
        for (int y=0;y<ch;y++) for (int x=0;x<2*cw;x++) {
            COLORREF pixel=GetPixel(memory,(4+2*i)*cw+x,y);
            if (!GetRValue(pixel) && !GetGValue(pixel)) continue;
            ++areas[i];
            if (y<top[i]) top[i]=y;
            if (x<left[i]) left[i]=x;
        }
    }
    check(areas[0]>0 && areas[1]>areas[0]*2,"color glyphs use the configured style size");
    check(top[0]>top[1] && left[0]<left[1],"emoji layout uses the grid baseline and left origin");
    termole_gdi_destroy(sized);
    startup_config custom={0};
    check(config_lua_text("return { main = { font_bold = 'Consolas' } }",&custom),"regular face for bold cells");
    termole_gdi_renderer *plain=termole_gdi_create_sized(L"Consolas",32,0,&custom.face_sizes,(termole_zoom){0},96);
    if (!plain) return 1;
    termole_gdi_colors(plain,0xffffff,0);
    termole_gdi_paint(plain,memory,&sample,0);
    int different=0,ink_plain=0;
    for (int y=0;y<ch;++y) for (int x=0;x<cw;++x) {
        COLORREF a=GetPixel(memory,x,y), b=GetPixel(memory,2*cw+x,y);
        if (a!=b) ++different;
        ink_plain+=GetGValue(a);
    }
    check(ink_plain>0 && !different,"configured regular face paints identical H in a bold cell");
    termole_gdi_destroy(plain);
    startup_config aa={0};
    check(config_lua_text("return { main = { font = 'Consolas:antialias=false', font_bold = 'Consolas:antialias=true' } }",&aa),"mixed smoothing");
    plain=termole_gdi_create_sized(L"Consolas",32,0,&aa.face_sizes,(termole_zoom){0},96);
    if (!plain) return 1;
    samples[0].codepoints[0]=samples[2].codepoints[0]='S';
    termole_gdi_colors(plain,0xffffff,0);
    termole_gdi_paint(plain,memory,&sample,0);
    for (int bold=0;bold<2;++bold) {
        int ink=0,partial=0,subpixel=0;
        for (int y=0;y<ch;++y) for (int x=0;x<cw;++x) {
            COLORREF pixel=GetPixel(memory,2*bold*cw+x,y);
            int level=GetGValue(pixel);
            subpixel+=GetRValue(pixel)!=level || GetBValue(pixel)!=level;
            ink+=level!=0;
            partial+=level>0 && level<255;
        }
        check(ink && !!partial==bold,"only smoothed face has partial coverage");
        if (!bold) check(!subpixel,"aliased face must have no colored edges");
        BOOL smoothing=FALSE;
        UINT type=0;
        if (bold && !GetSystemMetrics(SM_REMOTESESSION) &&
            SystemParametersInfoW(SPI_GETFONTSMOOTHING,0,&smoothing,0) && smoothing &&
            SystemParametersInfoW(SPI_GETFONTSMOOTHINGTYPE,0,&type,0) && type==FE_FONTSMOOTHINGCLEARTYPE)
            check(subpixel>0,"ClearType coverage reaches the output channels");
    }
    termole_gdi_destroy(plain);
    termole_gdi_destroy(large);
    SelectObject(memory, previous);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(NULL, screen);
    termole_gdi_destroy(renderer);
    termole_vt_free(vt);

    if (failures != 0) {
        fprintf(stderr, "%d GDI renderer check(s) failed\n", failures);
        return 1;
    }
    printf("PASS: C GDI renderer\n");
    return 0;
}
