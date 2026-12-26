#include "gui/gdi_render.h"

#include <stdio.h>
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

int main(void)
{
    fractional_grid();
    termole_vt* vt = NULL;
    if (termole_vt_create(20, 4, &vt) != TERMOLE_CORE_OK || !vt) {
        fprintf(stderr, "FAIL: create terminal\n");
        return 1;
    }
    const char* text = "Hi C GUI";
    check(termole_vt_feed(vt, text, strlen(text)) == TERMOLE_CORE_OK, "feed text");
    const termole_frame* frame = NULL;
    check(termole_vt_frame(vt, &frame) == TERMOLE_CORE_OK && frame != NULL, "frame");

    termole_face_sizes sizes={.points={12,0,9},.pixels={0,18},.dpi_aware=1};
    for (int pass=0;pass<4;++pass) {
        sizes.pixels[1]=pass<2 ? 18 : 14;
        termole_zoom zoom={.pixels=pass==1 || pass==2 ? 2 : 0};
        termole_gdi_renderer *actual=termole_gdi_create_sized(L"TermoleMissingFont,Consolas,Courier New",
            32,0,&sizes,zoom,192);
        termole_gdi_renderer *expected=termole_gdi_create(L"Consolas",sizes.pixels[1]+zoom.pixels,0);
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
        L"TermoleMissingFont, Consolas, Microsoft YaHei, Segoe UI Emoji", 20, 0);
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
    termole_gdi_destroy(chain);

    HDC screen = GetDC(NULL);
    HDC memory = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, 400, 160);
    HGDIOBJ previous = SelectObject(memory, bitmap);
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

    termole_gdi_renderer *toml = termole_gdi_create(
        L"Cascadia Mono, Microsoft YaHei, Segoe UI Emoji", 16.0*120/72, 0);
    check(toml != NULL, "create 16pt fallback chain at 125 percent");
    if (toml && !wcscmp(termole_gdi_family(toml,'A',0),L"Cascadia Mono"))
        check(termole_gdi_cell_width(toml)==16 && termole_gdi_cell_height(toml)==31,
              "Cascadia Mono grid matches DirectWrite at fractional em");
    termole_gdi_destroy(toml);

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
    termole_gdi_paint(large, memory, &sample, 0);
    int cw = (int)termole_gdi_cell_width(large), ch = (int)termole_gdi_cell_height(large);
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
