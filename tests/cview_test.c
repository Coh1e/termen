#define COBJMACROS
#include "gui/cview_layout.h"
#include "gui/win_surface.h"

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

static LRESULT CALLBACK parent_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    return DefWindowProcW(window, message, wparam, lparam);
}

static void pump(void)
{
    MSG message;
    while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}

static void check_print(termole_cview *view)
{
    HWND window = termole_cview_hwnd(view);
    RECT area;
    GetClientRect(window, &area);
    HDC screen = GetDC(window);
    HDC copy = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, area.right, area.bottom);
    HGDIOBJ old = SelectObject(copy, bitmap);
    uint64_t before = termole_cview_paint_count(view);
    SendMessageW(window, WM_PRINTCLIENT, (WPARAM)copy, PRF_CLIENT);
    COLORREF original = GetPixel(copy, 1, 1);
    termole_cview_set_selection(view, 0, 0, 23, 79);
    PatBlt(copy, 0, 0, area.right, area.bottom, WHITENESS);
    SendMessageW(window, WM_PRINTCLIENT, (WPARAM)copy, PRF_CLIENT);
    check(original != CLR_INVALID && GetPixel(copy, 1, 1) == original,
          "printing before WM_PAINT preserves the displayed selection");
    check(before == termole_cview_paint_count(view), "printing does not advance paint count");
    UpdateWindow(window);
    SendMessageW(window, WM_PRINTCLIENT, (WPARAM)copy, PRF_CLIENT);
    check(GetPixel(copy, 1, 1) != original, "printing reflects the newly painted selection");
    SelectObject(copy, old);
    DeleteObject(bitmap);
    DeleteDC(copy);
    ReleaseDC(window, screen);
}

static int feed(HANDLE writer, termole_session *session, const char *bytes, const char *marker)
{
    DWORD written;
    if (!WriteFile(writer, bytes, (DWORD)strlen(bytes), &written, NULL) || written != strlen(bytes))
        return 0;
    ULONGLONG start = GetTickCount64();
    do {
        char *text = NULL;
        termole_session_get_screen_text(session, &text, NULL);
        int found = text && strstr(text, marker);
        termole_free(text);
        if (found) return 1;
        Sleep(5);
    } while (GetTickCount64() - start < 2000);
    return 0;
}

static int reads_preview(termole_view *view, const char *word)
{
    char *text = NULL, *selection = NULL;
    size_t size = 0;
    int ok = !termole_view_get_text(view, &text, &size) && text && strstr(text, word) &&
             !termole_view_get_selection_text(view, &selection, &size) &&
             selection && !strcmp(selection, word);
    termole_free(text);
    termole_free(selection);
    return ok;
}

static void precision_probe(HWND parent,termole_session *session,HANDLE writer)
{
    termole_cview_options opts=TERMOLE_CVIEW_OPTIONS_INIT;
    opts.columns=40;
    opts.rows=10;
    termole_face_sizes sizes={.surface_depth=8};
    termole_cview *view=NULL;
    check(!cview_create_layout(parent,session,&opts,NULL,&sizes,NULL,&view),"precision host");
    if (!view) return;
    HWND child=termole_cview_hwnd(view);
    pump();
    check(feed(writer,session,"\033[?1049l\033[2J\033[Hsurvives","survives"),"precision input");
    termole_gdi_renderer *original=cview_renderer(view);
    win_surface *surface=termole_gdi_surface(original);
    win_surface_close(surface);
    surface->failed=true;
    uint16_t cols,rows;
    check(!termole_session_get_size(session,&cols,&rows),"precision grid");
    const unsigned depths[]={8,10,10,0,16,8}, expected[]={8,10,10,16,16,8};
    uint32_t pixels[64*32]={0};
    for (unsigned i=0;i<6;++i) {
        sizes.surface_depth=depths[i];
        sizes.gamma_correct=i==2 || i==3;
        IDXGISwapChain *old=surface->chain;
        check(!cview_scale_layout(view,&opts,NULL,&sizes,(termole_zoom){0},0),"precision reload");
        if (original!=cview_renderer(view)) {
            check(0,"precision reload keeps renderer and font resources");
            break;
        }
        if (!i) {
            check(surface->failed,"same format preserves software fallback");
            continue;
        }
        check(!surface->failed && surface->chain==(expected[i]==expected[i-1] ? old : NULL),
              "only format changes release the chain");
        if (!win_surface_draw(surface,child,pixels,64,32,expected[i],1,D3D_DRIVER_TYPE_WARP)) {
            check(0,"precision WARP chain");
            break;
        }
        HDC dc=GetDC(child);
        termole_cell cell={.width=1};
        termole_frame frame={.columns=1,.rows=1,.cells=&cell};
        IDXGISwapChain *primed=surface->chain;
        termole_gdi_present(original,child,dc,&frame,1,64,32);
        ReleaseDC(child,dc);
        DXGI_SWAP_CHAIN_DESC desc={0};
        DXGI_FORMAT format=expected[i]==10 ? DXGI_FORMAT_R10G10B10A2_UNORM :
                           expected[i]==16 ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_B8G8R8A8_UNORM;
        check(surface->chain==primed && SUCCEEDED(IDXGISwapChain_GetDesc(primed,&desc)) &&
              desc.BufferDesc.Format==format,"requested DXGI precision");
        uint16_t w,h;
        char *text=NULL;
        check(!termole_session_get_size(session,&w,&h) && w==cols && h==rows &&
              !termole_session_get_screen_text(session,&text,NULL) && text && strstr(text,"survives"),
              "precision reload preserves terminal text and grid");
        termole_free(text);
    }
    for (int border=16;border>=0;border-=16) {
        grid_layout layout={.border.width=border};
        uint16_t w,h;
        char *text=NULL;
        check(!cview_scale_layout(view,&opts,&layout,&sizes,(termole_zoom){0},0) &&
              !termole_session_get_size(session,&w,&h) &&
              (border ? w<cols && h<rows : w==cols && h==rows) &&
              !termole_session_get_screen_text(session,&text,NULL) && text && strstr(text,"survives"),
              "border reload reflows and restores the grid without losing text");
        termole_free(text);
    }
    termole_cview_destroy(view);
}

static void preview(HWND parent)
{
    wchar_t exe[MAX_PATH];
    const wchar_t *args[] = {L"stream"};
    HANDLE reader, writer;
    if (!GetModuleFileNameW(NULL, exe, MAX_PATH) || !CreatePipe(&reader, &writer, NULL, 0)) {
        check(0, "preview child setup");
        return;
    }
    termole_session_options options = TERMOLE_SESSION_OPTIONS_INIT;
    options.program = exe;
    options.arguments = args;
    options.argument_count = 1;
    options.stdin_handle = reader;
    options.stdout_handle = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_WRITE, NULL,
                                        OPEN_EXISTING, 0, NULL);
    termole_session *session = NULL;
    termole_view *view = NULL;
    termole_view_options style = TERMOLE_VIEW_OPTIONS_INIT;
    check(!termole_session_create(&options, &session) &&
          !termole_view_create(session, parent, &style, &view), "preview host");
    CloseHandle(reader);
    CloseHandle(options.stdout_handle);
    if (view) {
        HWND window = termole_view_hwnd(view);
        pump();
        check(feed(writer, session, "\033[?1049h\033[2J\033[2;1HOld\033[4;1HTail\033[?25h", "Tail"),
              "initial preview parsed");
        RedrawWindow(window, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
        termole_view_set_selection(view, 1, 0, 1, 2);
        check(feed(writer, session, "\033[?25l\033[2;1HNew", "New"), "partial header parsed");
        RedrawWindow(window, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
        check(reads_preview(view, "Old"), "partial update retains header and selection");
        check(feed(writer, session, "\033[4;1H\033[2K\033[5;1HComplete\033[?25h", "Complete"),
              "completed preview parsed");
        RedrawWindow(window, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
        check(reads_preview(view, "New"), "completed update publishes text and selection");
        check(feed(writer, session, "\033[?25l\033[2;1HEnd", "End"), "hidden cursor parsed");
        ULONGLONG start = GetTickCount64();
        while (GetTickCount64() - start < 2500 && !reads_preview(view, "End")) {
            pump();
            Sleep(10);
        }
        check(reads_preview(view, "End"), "hidden cursor cannot stall output indefinitely");
        termole_view_destroy(view);
        precision_probe(parent,session,writer);
    }
    CloseHandle(writer);
    termole_session_destroy(session);
}

static void resize_probe(HWND parent, termole_session *session)
{
    termole_cview_options opts = TERMOLE_CVIEW_OPTIONS_INIT;
    opts.columns = 80;
    opts.rows = 24;
    grid_layout layout = {.left=1, .top=3, .right=6, .bottom=8, .snap=true, .delay_ms=60000};
    termole_cview *view = NULL;
    check(!cview_create_layout(parent, session, &opts, &layout, NULL, NULL, &view), "resize host");
    if (!view) return;
    HWND child = termole_cview_hwnd(view);
    pump();
    RECT r;
    grid_layout p;
    GetClientRect(child, &r);
    check(grid_scale(layout,GetDpiForWindow(child),&p), "scaled padding");
    int cw = (r.right - grid_horizontal(p))/80;
    int ch = (r.bottom - grid_vertical(p))/24;
    int w = 53*cw + grid_horizontal(p), h = 16*ch + grid_vertical(p);
    uint16_t cols=0, rows=0;
    cview_sizing(view,true);
    MoveWindow(child,0,0,w,h,TRUE);
    SendMessageW(child,WM_TIMER,7,0);
    RedrawWindow(child,NULL,NULL,RDW_INVALIDATE|RDW_UPDATENOW);
    check(!termole_session_get_size(session,&cols,&rows) && cols==80 && rows==24,
          "stale timer and paint do not reflow during a drag");
    MoveWindow(child,0,0,w+cw,h,TRUE);
    cview_sizing(view,false);
    check(!termole_session_get_size(session,&cols,&rows) && cols==54 && rows==16,
          "release commits the latest pending grid");
    layout.delay_ms=0;
    layout.snap=false;
    check(!cview_scale_layout(view,&opts,&layout,NULL,(termole_zoom){0},0), "disable resize delay");
    RECT proposed = {0,0,123,456};
    check(!cview_snap_rect(view,parent,WMSZ_BOTTOMRIGHT,&proposed) &&
          proposed.right==123 && proposed.bottom==456, "disabled snapping leaves both edges untouched");
    cview_sizing(view,true);
    MoveWindow(child,0,0,w,h,TRUE);
    check(!termole_session_get_size(session,&cols,&rows) && cols==53 && rows==16,
          "zero delay resizes immediately");
    cview_sizing(view,false);
    layout.delay_ms=100;
    check(!cview_scale_layout(view,&opts,&layout,NULL,(termole_zoom){0},0), "restore resize delay");
    cview_sizing(view,true);
    MoveWindow(child,0,0,w+cw,h,TRUE);
    ULONGLONG start=GetTickCount64();
    do {
        pump();
        termole_session_get_size(session,&cols,&rows);
        Sleep(5);
    } while (cols!=54 && GetTickCount64()-start<1500);
    check(cols==54 && rows==16 && GetTickCount64()-start>=95,"timer commits a paused drag");
    cview_sizing(view,false);
    termole_cview_destroy(view);
}

static void idle_paint(termole_session *session, termole_cview *view)
{
    SetFocus(NULL);
    /* Do not mistake delayed shell startup for an idle paint. The caret
       keeps the input echo from satisfying the output check. */
    const char ready[]="echo T21-REA^DY\r";
    check(termole_session_write(session,ready,sizeof ready-1)==TERMOLE_STATUS_OK,"write idle probe");
    ULONGLONG start=GetTickCount64();
    int started=0;
    while (!started && GetTickCount64()-start<5000) {
        pump();
        char *text=NULL;
        size_t length=0;
        if (termole_session_get_screen_text(session,&text,&length)==TERMOLE_STATUS_OK)
            started=text && strstr(text,"T21-READY")!=NULL;
        termole_free(text);
        Sleep(10);
    }
    check(started,"cmd executed idle probe");
    start=GetTickCount64();
    while (GetTickCount64()-start<1500) { pump(); Sleep(10); }
    uint64_t before=termole_cview_paint_count(view);
    start=GetTickCount64();
    while (GetTickCount64()-start<5000) { pump(); Sleep(10); }
    uint64_t after=termole_cview_paint_count(view);
    printf("idle repaint count %llu -> %llu\n",(unsigned long long)before,(unsigned long long)after);
    check(before && after==before,"t21 idle paint count stable for five seconds");
    const char command[]="echo T21-LAT^ENCY\r";
    check(termole_session_write(session,command,sizeof command-1)==TERMOLE_STATUS_OK,"write marker");
    int seen=0;
    start=GetTickCount64();
    while (!seen && GetTickCount64()-start<5000) {
        char *text=NULL;
        size_t len=0;
        if (termole_session_get_screen_text(session,&text,&len)==TERMOLE_STATUS_OK)
            seen=text && strstr(text,"T21-LATENCY")!=NULL;
        termole_free(text);
        Sleep(10);
    }
    Sleep(200);
    pump();
    check(seen && termole_cview_paint_count(view)>after,"output restarts painting");
}

int main(int argc,char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "stream")) {
        char buf[512];
        DWORD n, sent;
        while (ReadFile(GetStdHandle(STD_INPUT_HANDLE), buf, sizeof buf, &n, NULL) && n)
            if (!WriteFile(GetStdHandle(STD_ERROR_HANDLE), buf, n, &sent, NULL) || sent != n) return 2;
        return 0;
    }
    WNDCLASSEXW window_class;
    memset(&window_class, 0, sizeof(window_class));
    window_class.cbSize = sizeof(window_class);
    window_class.lpfnWndProc = parent_proc;
    window_class.hInstance = GetModuleHandleW(NULL);
    window_class.lpszClassName = L"TermoleCViewParent";
    RegisterClassExW(&window_class);

    HWND parent = CreateWindowExW(0, L"TermoleCViewParent", L"CView probe", WS_POPUP,
                                  0, 0, 640, 400, NULL, NULL, GetModuleHandleW(NULL), NULL);
    check(parent != NULL, "parent window");

    ShowWindow(parent, SW_SHOWNA);
    UpdateWindow(parent);
    if (argc == 2 && !strcmp(argv[1], "preview")) {
        preview(parent);
        DestroyWindow(parent);
        return failures != 0;
    }
    termole_session_options options = TERMOLE_SESSION_OPTIONS_INIT;
    options.program = L"cmd.exe";
    options.columns = 80;
    options.rows = 24;
    termole_session* session = NULL;
    check(termole_session_create(&options, &session) == TERMOLE_STATUS_OK, "session");

    if (argc==2 && !strcmp(argv[1],"resize")) {
        if (session) resize_probe(parent, session);
        termole_session_destroy(session);
        DestroyWindow(parent);
        return failures != 0;
    }
    termole_cview_options view_options = TERMOLE_CVIEW_OPTIONS_INIT;
    termole_cview* view = NULL;
    view_options.size=offsetof(termole_cview_options,tui)-1;
    check(termole_cview_create(parent,session,&view_options,&view)==TERMOLE_STATUS_ABI_MISMATCH && !view,
          "short ABI 1 prefix rejected");
    view_options.size=offsetof(termole_cview_options,tui);
    check(termole_cview_create(parent,session,&view_options,&view)==TERMOLE_STATUS_OK && view,
          "original ABI 1 prefix accepted");
    if (view) termole_cview_destroy(view);
    view=NULL;
    view_options.size=sizeof view_options;
    check(termole_cview_create(parent, session, &view_options, &view) == TERMOLE_STATUS_OK,
          "C view created");
    if (view) {
        ShowWindow(termole_cview_hwnd(view), SW_SHOW);
        if (argc==2 && !strcmp(argv[1],"idle")) {
            idle_paint(session,view);
            termole_cview_destroy(view);
            termole_session_destroy(session);
            DestroyWindow(parent);
            return failures!=0;
        }
        (void)termole_session_write(session, "echo C-VIEW-MARKER\r\n", 20);
        InvalidateRect(termole_cview_hwnd(view), NULL, TRUE);
        RedrawWindow(termole_cview_hwnd(view), NULL, NULL,
                     RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
        for (int index = 0; index < 100; ++index) {
            pump();
            Sleep(20);
        }
        check(termole_cview_paint_count(view) > 0, "C view painted");
        RedrawWindow(termole_cview_hwnd(view), NULL, NULL,
                     RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
        HDC dc = GetDC(termole_cview_hwnd(view));
        int ink = 0;
        if (dc) {
            // Read the window once instead of synchronizing GDI for each sample.
            BITMAPINFO info = {.bmiHeader = {.biSize=sizeof(BITMAPINFOHEADER),
                .biWidth=600,.biHeight=-300,.biPlanes=1,.biBitCount=32,.biCompression=BI_RGB}};
            void *bits = NULL;
            HDC copy = CreateCompatibleDC(dc);
            HBITMAP image = CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,NULL,0);
            HGDIOBJ old = copy && image ? SelectObject(copy,image) : NULL;
            int captured = old && old!=HGDI_ERROR &&
                BitBlt(copy,0,0,600,300,dc,0,0,SRCCOPY) && GdiFlush();
            check(captured,"capture C view pixels");
            if (captured) {
                const DWORD *pixels = bits;
                for (int y = 0; y < 300; y += 2) {
                    for (int x = 0; x < 600; x += 2) {
                        DWORD pixel = pixels[y*600+x] & 0xffffff;
                        if (pixel != 0x0c0c0c && pixel != 0) ++ink;
                    }
                }
            }
            if (old && old!=HGDI_ERROR) SelectObject(copy,old);
            if (image) DeleteObject(image);
            if (copy) DeleteDC(copy);
            ReleaseDC(termole_cview_hwnd(view), dc);
        }
        check(ink > 20, "C view draws text pixels");
        check_print(view);
        char* selected = NULL;
        size_t selected_size = 0;
        check(termole_cview_get_selection_text(view, &selected, &selected_size) ==
                  TERMOLE_STATUS_OK &&
                  selected && selected_size > 0,
              "C view selection text");
        termole_free(selected);
        termole_cview_clear_selection(view);
        check(termole_cview_get_selection_text(view, &selected, &selected_size) ==
                  TERMOLE_STATUS_INVALID_STATE,
              "cleared C view selection is empty");
        check(termole_cview_hwnd(view) != NULL, "C view has a window");
        termole_cview_destroy(view);
    }

    termole_cview_options light_options = TERMOLE_CVIEW_OPTIONS_INIT;
    light_options.font_family = L"Consolas";
    light_options.font_size = 24;
    light_options.theme = 1;
    termole_cview* light_view = NULL;
    check(termole_cview_create(parent, session, &light_options, &light_view) == TERMOLE_STATUS_OK,
          "light C view created");
    if (light_view) {
        RedrawWindow(termole_cview_hwnd(light_view), NULL, NULL,
                     RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
        HDC dc = GetDC(termole_cview_hwnd(light_view));
        if (dc) {
            const COLORREF corner = GetPixel(dc, 2, 2);
            ReleaseDC(termole_cview_hwnd(light_view), dc);
            check(corner == RGB(250, 250, 250), "C view light theme background");
        }
        termole_cview_destroy(light_view);
    }

    termole_view_options host_options = TERMOLE_VIEW_OPTIONS_INIT;
    termole_view *host = NULL, *duplicate = NULL;
    check(termole_view_create(session, parent, &host_options, &host) == TERMOLE_STATUS_OK,
          "public view attaches after C view teardown");
    if (host) {
        check(termole_view_create(session, parent, &host_options, &duplicate) ==
              TERMOLE_STATUS_INVALID_STATE && !duplicate, "reject duplicate attachment");
        char *empty=NULL;
        size_t length=42;
        check(!termole_view_set_selection(host,0,0,0,0) && !termole_view_clear_selection(host) &&
              !termole_view_get_selection_text(host,&empty,&length) && empty && !*empty && !length,
              "cleared ABI 3 selection returns owned empty text");
        termole_free(empty);
        empty=NULL;
        check(!termole_view_get_selection_text(host,&empty,NULL) && empty && !*empty,
              "selection length output is optional");
        termole_free(empty);
        termole_session_destroy(session);
        session = NULL;
        HWND child = termole_view_hwnd(host);
        const wchar_t command[] = L"echo VIEW-VX\bC\r";
        for (const wchar_t *p = command; *p; ++p) SendMessageW(child, WM_CHAR, *p, 0);
        int found = 0;
        ULONGLONG start = GetTickCount64();
        while (!found && GetTickCount64() - start < 4000) {
            pump();
            char *text = NULL;
            size_t len = 0;
            if (termole_view_get_text(host, &text, &len) == TERMOLE_STATUS_OK)
                found = text && strstr(text, "VIEW-VC") != NULL;
            termole_free(text);
            Sleep(10);
        }
        check(found, "host retains session and edits input with injected Backspace");
        float w = 0, h = 0, dw = 0, dh = 0, first_height = 0;
        for (UINT dpi = 96; dpi <= 192; dpi += 24) {
            SendMessageW(child, WM_DPICHANGED, MAKEWPARAM(dpi, dpi), 0);
            check(!termole_view_get_cell_metrics(host, &w, &h) &&
                  !termole_view_get_cell_metrics_dip(host, &dw, &dh) &&
                  w > 0 && h > 0 && (int)(dw * dpi / 96 + 0.5f) == (int)w &&
                  (int)(dh * dpi / 96 + 0.5f) == (int)h, "pixel and DIP metrics agree");
            if (dpi == 96) first_height = h;
        }
        check(h > first_height, "forwarded DPI changes rebuild the rendered grid");
        check(termole_view_get_cell_metrics_dip(host, NULL, &dh) == TERMOLE_STATUS_INVALID_ARGUMENT,
              "invalid DIP output rejected");
        termole_view_destroy(host);
        check(!IsWindow(child), "public view destroys child");
    }
    termole_session_destroy(session);
    DestroyWindow(parent);

    if (failures != 0) {
        fprintf(stderr, "%d C view check(s) failed\n", failures);
        return 1;
    }
    printf("PASS: C view\n");
    return 0;
}
