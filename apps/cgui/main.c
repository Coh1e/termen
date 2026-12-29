#include "common/diagnostic.h"
#include "common/render_batch.h"
#include "common/render_trace.h"
#include "common/win_pipe_caller.h"
#include "session/view_notify.h"
#include "main.h"
#include <dwmapi.h>
#include "win_caption.h"
#include "terminal_spawn.h"
#include "launch.h"
#include "tray.h"
#include "session/tray_session.h"
#include "window_app_id.h"
#include "core/app_id.h"
#include "cli.h"
#include "gui/cview_layout.h"
#include "gui/gdi_render.h"

#include <windows.h>
#include <shellapi.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static _Thread_local termole_session* g_session;
static _Thread_local termole_cview* g_view;
static _Thread_local bool double_click_maximize;

static void apply_native_frame(HWND window,const startup_config *cfg)
{
    // Windows 11 DWMWA_CAPTION_COLOR, TEXT_COLOR and BORDER_COLOR.
    static const DWORD attributes[]={35,36,34};
    double_click_maximize=cfg->double_click_maximize;
    for (unsigned i=0;i<3;i++) {
        HRESULT hr=DwmSetWindowAttribute(window,attributes[i],&cfg->frame_colors[i],sizeof(COLORREF));
        if (FAILED(hr) && cfg->frame_colors[i]!=UINT32_MAX)
            app_log(APP_WARNING,"termen: cannot set frame attribute %lu (0x%08lx)\n",attributes[i],(unsigned long)hr);
    }
}
enum { CLOSE_ON_EXIT, KEEP_FAILED, HOLD_OUTPUT };
static _Thread_local bool closed_by_user;
static _Thread_local HANDLE pipe_caller;

static bool pipe_caller_gone(void)
{
    return pipe_caller && WaitForSingleObject(pipe_caller, 0) != WAIT_TIMEOUT;
}

static bool open_url(void *context,const launch_command *cmd)
{
    bool ok=launch_prepared(context,cmd);
    if (!ok) app_log(APP_ERROR,"termen: cannot launch URL handler\n");
    return ok;
}

static char *visible_text(void *session,int offset,size_t *size)
{
    char *bytes=NULL;
    return termole_session_get_text_at(session,offset,&bytes,size)==TERMOLE_STATUS_OK ? bytes : NULL;
}

static bool script_metadata(void *view,script_info *out)
{
    out->scroll_offset=termole_cview_scroll_offset(view);
    termole_modes modes;
    char *title=NULL;
    size_t length=0;
    if (termole_session_get_size(g_session,&out->cols,&out->rows)!=TERMOLE_STATUS_OK ||
        termole_session_get_modes(g_session,&modes)!=TERMOLE_STATUS_OK ||
        termole_session_get_title(g_session,&title,&length)!=TERMOLE_STATUS_OK) return false;
    out->alternate=modes.alternate_screen;
    if (length && length<sizeof out->title) memcpy(out->title,title,length);
    termole_free(title);
    termole_session_directory_uri(g_session,out->directory,sizeof out->directory);
    return length<sizeof out->title;
}

static char *script_snapshot(void *view,enum script_text source,size_t *size)
{
    char *bytes=NULL;
    termole_status status;
    if (source==SCRIPT_SELECTED) status=termole_cview_get_selection_text(view,&bytes,size);
    else if (source==SCRIPT_OUTPUT) status=termole_session_get_command_output(g_session,&bytes,size);
    else status=termole_session_get_text_at(g_session,source==SCRIPT_SCROLLBACK ? -1 :
        termole_cview_scroll_offset(view),&bytes,size);
    return status==TERMOLE_STATUS_OK ? bytes : NULL;
}

static bool script_input(void *view,const char *data,size_t length)
{
    (void)view;
    return termole_session_write(g_session,data,length)==TERMOLE_STATUS_OK;
}

static bool script_select(void *view,const int *coords,bool block)
{
    return termole_cview_select_visible(view,coords,block)!=0;
}

static bool approve_reload(void *context)
{
    return reload_vote(context,true);
}

static void emit_window(script_host *host,const char *event,uint16_t cols,uint16_t rows)
{
    if (!script_queue(host,event,cols,rows)) app_log(APP_WARNING,"termen: cannot queue script event\n");
}

static void env_text(const wchar_t* name, wchar_t* out, size_t capacity)
{
    if (!capacity) return;
    out[0] = L'\0';
    const DWORD length = GetEnvironmentVariableW(name, out, (DWORD)capacity);
    if (length == 0 || length >= capacity) out[0] = L'\0';
}

static int env_int(const wchar_t* name, int fallback)
{
    wchar_t buffer[32];
    env_text(name, buffer, sizeof(buffer) / sizeof(buffer[0]));
    return buffer[0] ? (int)wcstol(buffer, NULL, 10) : fallback;
}

/* Preserve requested rows and columns. A grid larger than the work area
   starts at its top left so the caption and first cells remain accessible. */
static void place_initial_window(HWND window, HMONITOR monitor)
{
    MONITORINFO info = {0};
    info.cbSize = sizeof info;
    RECT rect;
    if (!GetMonitorInfoW(monitor, &info) || !GetWindowRect(window, &rect)) return;
    const RECT work = info.rcWork;
    LONG x = rect.left, y = rect.top;
    if (rect.right > work.right) x -= rect.right - work.right;
    if (rect.bottom > work.bottom) y -= rect.bottom - work.bottom;
    if (x < work.left) x = work.left;
    if (y < work.top) y = work.top;
    if (x != rect.left || y != rect.top)
        SetWindowPos(window, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

typedef struct {
    WINDOWPLACEMENT placement;
    LONG_PTR style;
    bool active;
} fullscreen_state;

static _Thread_local window_caption caption;
static _Thread_local DWORD normal_frame;
static _Thread_local bool hide_maximized, in_fullscreen;
static _Thread_local fullscreen_state fullscreen;

static void configure_frame(const startup_config *cfg,bool borderless)
{
    normal_frame=borderless ? WS_POPUP : cfg->decorations==FRAME_NONE ?
        WS_POPUP|WS_SYSMENU|WS_MINIMIZEBOX|WS_MAXIMIZEBOX : WS_OVERLAPPEDWINDOW;
    caption_configure(&caption,cfg);
    if (borderless) caption.layout.custom_caption=false;
    if (caption.layout.custom_caption) normal_frame&=~WS_CAPTION;
    hide_maximized=cfg->layout.hide_maximized;
}

static DWORD frame_style(DWORD style,bool maximized)
{
    DWORD frame=normal_frame;
    if (maximized && hide_maximized) frame&=~WS_CAPTION;
    return (style & ~(WS_POPUP|WS_OVERLAPPEDWINDOW)) | frame;
}

static void sync_frame(HWND window,bool preserve_client)
{
    if (in_fullscreen || IsIconic(window)) return;
    DWORD old=(DWORD)GetWindowLongPtrW(window,GWL_STYLE);
    DWORD style=frame_style(old,IsZoomed(window));
    if (old==style) return;
    RECT r={0};
    UINT flags=SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED;
    if (!preserve_client || IsZoomed(window) || !GetClientRect(window,&r) ||
        !AdjustWindowRectExForDpi(&r,style,FALSE,(DWORD)GetWindowLongPtrW(window,GWL_EXSTYLE),GetDpiForWindow(window)))
        flags|=SWP_NOSIZE;
    SetWindowLongPtrW(window,GWL_STYLE,style);
    SetWindowPos(window,NULL,0,0,r.right-r.left,r.bottom-r.top,flags);
}

static void toggle_fullscreen(HWND window, fullscreen_state *state)
{
    UINT flags=SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED;
    if (state->active) {
        in_fullscreen=false;
        SetWindowLongPtrW(window,GWL_STYLE,frame_style((DWORD)state->style,false));
        SetWindowPlacement(window,&state->placement);
        SetWindowPos(window,NULL,0,0,0,0,flags|SWP_NOMOVE|SWP_NOSIZE);
        state->active=false;
        return;
    }
    MONITORINFO monitor={.cbSize=sizeof monitor};
    state->placement.length=sizeof state->placement;
    if (!GetWindowPlacement(window,&state->placement) ||
        !GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&monitor)) return;
    if (IsZoomed(window)) ShowWindow(window,SW_RESTORE);
    state->style=GetWindowLongPtrW(window,GWL_STYLE);
    RECT r=monitor.rcMonitor;
    // Changing the frame can synchronously deliver WM_SIZE.
    in_fullscreen=state->active=true;
    SetWindowLongPtrW(window,GWL_STYLE,(state->style & ~WS_OVERLAPPEDWINDOW)|WS_POPUP);
    if (!SetWindowPos(window,NULL,r.left,r.top,r.right-r.left,r.bottom-r.top,flags))
        toggle_fullscreen(window,state);
}

static void update_pixels(HWND window)
{
    RECT client;
    if (!g_session || IsIconic(window) || !GetClientRect(window,&client)) return;
    termole_window_pixels pixels={client.right,client.bottom,0,0};
    MONITORINFO info={0};
    info.cbSize=sizeof info;
    if (GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&info)) {
        pixels.monitor_width=info.rcMonitor.right-info.rcMonitor.left;
        pixels.monitor_height=info.rcMonitor.bottom-info.rcMonitor.top;
    }
    termole_session_window_pixels(g_session,pixels);
}

static void position_canvas(HWND window)
{
    RECT client;
    GetClientRect(window,&client);
    int y=caption_bounds(&caption,window,in_fullscreen).bottom;
    MoveWindow(termole_cview_hwnd(g_view),0,y,client.right,client.bottom>y ? client.bottom-y : 0,TRUE);
    if (y) InvalidateRect(window,NULL,FALSE);
}

static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    switch (message) {
    case TERMOLE_CVIEW_ACTION:
        if (wparam==ACTION_FULLSCREEN) toggle_fullscreen(window,&fullscreen);
        else if (wparam==ACTION_MAXIMIZE) {
            bool restore=!fullscreen.active && IsZoomed(window);
            if (fullscreen.active) toggle_fullscreen(window,&fullscreen);
            ShowWindow(window,restore ? SW_RESTORE : SW_MAXIMIZE);
        }
        return 0;
    case TERMOLE_TRAY_EVENT:
        PostMessageW(window,TERMOLE_TRAY_DISPATCH,wparam,lparam);
        return 0;
    case WM_SETTEXT: {
        LRESULT result=DefWindowProcW(window,message,wparam,lparam);
        if (caption.layout.custom_caption) InvalidateRect(window,NULL,FALSE);
        return result;
    }
    case WM_PAINT: {
        caption_rect r=caption_bounds(&caption,window,in_fullscreen);
        if (!r.bottom) return DefWindowProcW(window,message,wparam,lparam);
        PAINTSTRUCT paint;
        HDC dc=BeginPaint(window,&paint);
        caption_draw(&caption,r,window,dc);
        EndPaint(window,&paint);
        return 0;
    }
    case WM_NCHITTEST: {
        POINT pt={GET_X_LPARAM(lparam),GET_Y_LPARAM(lparam)};
        ScreenToClient(window,&pt);
        int hit=caption_hit(caption_bounds(&caption,window,in_fullscreen),pt);
        return hit ? hit : DefWindowProcW(window,message,wparam,lparam);
    }
    case WM_NCLBUTTONDOWN:
        if (caption_bounds(&caption,window,in_fullscreen).bottom &&
            (wparam==HTMINBUTTON || wparam==HTMAXBUTTON || wparam==HTCLOSE)) {
            SetCapture(window);
            if (GetCapture()==window) caption.pressed=(int)wparam;
            return 0;
        }
        return DefWindowProcW(window,message,wparam,lparam);
    case WM_CAPTURECHANGED:
        caption.pressed=0;
        return DefWindowProcW(window,message,wparam,lparam);
    case WM_LBUTTONUP:
        if (caption.pressed) {
            int pressed=caption.pressed;
            POINT pt={GET_X_LPARAM(lparam),GET_Y_LPARAM(lparam)};
            ReleaseCapture();
            caption.pressed=0;
            if (caption_hit(caption_bounds(&caption,window,in_fullscreen),pt)==pressed)
                PostMessageW(window,WM_SYSCOMMAND,pressed==HTCLOSE ? SC_CLOSE :
                    pressed==HTMINBUTTON ? SC_MINIMIZE : IsZoomed(window) ? SC_RESTORE : SC_MAXIMIZE,0);
            return 0;
        }
        return DefWindowProcW(window,message,wparam,lparam);
    case WM_NCLBUTTONDBLCLK:
        if (wparam==HTCAPTION && !double_click_maximize) return 0;
        return DefWindowProcW(window,message,wparam,lparam);
    case WM_GETMINMAXINFO: {
        MINMAXINFO *limits = (MINMAXINFO *)lparam;
        /* A requested character grid can exceed the current monitor. */
        if (limits->ptMaxTrackSize.x < 16384) limits->ptMaxTrackSize.x = 16384;
        if (limits->ptMaxTrackSize.y < 16384) limits->ptMaxTrackSize.y = 16384;
        return 0;
    }
    case WM_SETFOCUS:
        if (g_view) SetFocus(termole_cview_hwnd(g_view));
        return 0;
    case WM_APPCOMMAND:
        if (g_view && GET_APPCOMMAND_LPARAM(lparam)>0 &&
            GET_APPCOMMAND_LPARAM(lparam)<=APPCOMMAND_MEDIA_CHANNEL_DOWN)
            return SendMessageW(termole_cview_hwnd(g_view), message, wparam, lparam);
        return DefWindowProcW(window, message, wparam, lparam);
    case WM_PRINTCLIENT: {
        HDC dc=(HDC)wparam;
        caption_rect r=caption_bounds(&caption,window,in_fullscreen);
        caption_draw(&caption,r,window,dc);
        int saved=SaveDC(dc);
        OffsetViewportOrgEx(dc,0,r.bottom,NULL);
        if (g_view) SendMessageW(termole_cview_hwnd(g_view), message, wparam, lparam);
        RestoreDC(dc,saved);
        return 0;
    }
    case WM_DPICHANGED: {
        const RECT *target = (const RECT *)lparam;
        SetWindowPos(window, NULL, target->left, target->top, target->right - target->left,
                     target->bottom - target->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_DISPLAYCHANGE:
        cview_monitor_changed(g_view);
        update_pixels(window);
        cview_background_changed(g_view);
        return DefWindowProcW(window,message,wparam,lparam);
    case WM_SETTINGCHANGE:
    case WM_THEMECHANGED:
    case WM_DWMCOMPOSITIONCHANGED:
        cview_background_changed(g_view);
        return DefWindowProcW(window,message,wparam,lparam);
    case WM_WINDOWPOSCHANGED:
        if (!(((WINDOWPOS *)lparam)->flags & SWP_NOMOVE)) cview_monitor_changed(g_view);
        update_pixels(window);
        if (g_session) termole_session_visibility(g_session,IsWindowVisible(window) && !IsIconic(window));
        return DefWindowProcW(window,message,wparam,lparam);
    case WM_ENTERSIZEMOVE:
    case WM_EXITSIZEMOVE:
        cview_sizing(g_view, message == WM_ENTERSIZEMOVE);
        return 0;
    case WM_SIZING:
        return cview_snap_rect(g_view, window, wparam, (RECT *)lparam) ? TRUE :
               DefWindowProcW(window, message, wparam, lparam);
    case WM_SIZE:
        sync_frame(window,false);
        if (g_view) position_canvas(window);
        return 0;
    case WM_CLOSE:
        /* Sent closes (including the system menu) can bypass GetMessage. */
        closed_by_user=true;
        DestroyWindow(window);
        return 0;
    case WM_TIMER:
        if (wparam == 1) {
            if ((hosted_mode && !hosted_mode->alive(hosted_mode->context)) ||
                pipe_caller_gone()) {
                SendMessageW(window,WM_CANCELMODE,0,0);
                DestroyWindow(window);
                return 0;
            }
            // Retain the timer for client disconnects and reload requests.
            LONG_PTR retention=GetWindowLongPtrW(window,GWLP_USERDATA);
            if (retention==HOLD_OUTPUT) return 0;
            int running = 1;
            if (termole_session_is_running(g_session, &running) == TERMOLE_STATUS_OK && !running) {
                int32_t code = 0;
                if (retention==KEEP_FAILED &&
                    termole_session_get_exit_code(g_session, &code) == TERMOLE_STATUS_OK && code)
                    KillTimer(window, 1);
                else
                    DestroyWindow(window);
            }
        }
        return 0;
    case WM_NCDESTROY: {
        HICON icon=(HICON)RemovePropW(window,L"Termen.WindowIcon");
        LRESULT result=DefWindowProcW(window,message,wparam,lparam);
        if (icon) DestroyIcon(icon);
        return result;
    }
    case WM_DESTROY:
        caption_release(&caption);
        caption.pressed=0;
        if (GetPropW(window,L"Termen.AppId")) set_window_app_id(window,"");
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(window, message, wparam, lparam);
    }
}

/* Keep the standalone default fractional through zoom and DPI scaling.
   Do not round through the integer ABI or change explicitly sized faces. */
static void default_face_size(termole_face_sizes *sizes)
{
    termole_face *face=&sizes->lists[0].faces[0];
    if (!face->pixels && !face->points) face->points=16.37*72.0/96.0;
}

int termole_cgui_run(HINSTANCE instance, const termole_cgui_options* options, int show)
{
    closed_by_user=false;
    WNDCLASSEXW window_class;
    memset(&window_class, 0, sizeof(window_class));
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_HREDRAW | CS_VREDRAW;
    window_class.lpfnWndProc = window_proc;
    window_class.hInstance = instance;
    window_class.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(100));
    window_class.hIconSm = (HICON)LoadImageW(instance, MAKEINTRESOURCEW(100), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED);
    window_class.hCursor = LoadCursorW(NULL, IDC_IBEAM);
    window_class.lpszClassName = L"TermenCGui";
    if (!RegisterClassExW(&window_class) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) return 1;

    wchar_t title[128];
    env_text(L"TERMOLE_CGUI_TITLE", title, sizeof(title) / sizeof(title[0]));
    if (!title[0]) wcscpy(title, L"Termen");
    int width = options->width ? options->width : env_int(L"TERMOLE_CGUI_WIDTH", 0);
    int height = options->height ? options->height : env_int(L"TERMOLE_CGUI_HEIGHT", 0);
    bool use_grid = options->config.has_size || (!width && !height);
    if (!width) width = 1000;
    if (!height) height = 640;
    if (width < 200) width = 200;
    if (height < 120) height = 120;
    configure_frame(&options->config,options->borderless);
    fullscreen=(fullscreen_state){0};
    in_fullscreen=false;
    HWND window = CreateWindowExW(0, L"TermenCGui", options->title ? options->title : title,
                                  options->borderless ? WS_POPUP : WS_OVERLAPPEDWINDOW, CW_USEDEFAULT,
                                  CW_USEDEFAULT, width, height, NULL, NULL, instance, NULL);
    if (!window) return 1;
    if (options->legacy.icon) {
        HICON icon=(HICON)LoadImageW(NULL,options->legacy.icon,IMAGE_ICON,0,0,LR_LOADFROMFILE|LR_DEFAULTSIZE);
        if (!icon || !SetPropW(window,L"Termen.WindowIcon",icon)) {
            if (icon) DestroyIcon(icon);
            fputs("termen: cannot load --icon file\n",stderr);
            DestroyWindow(window);
            return 2;
        }
        SendMessageW(window,WM_SETICON,ICON_BIG,(LPARAM)icon);
        SendMessageW(window,WM_SETICON,ICON_SMALL,(LPARAM)icon);
    }
    sync_frame(window,false);
    apply_native_frame(window,&options->config);
    if (options->config.app_id[0] && !set_window_app_id(window,options->config.app_id)) {
        app_log(APP_ERROR,"termen: cannot set window app-id\n");
        DestroyWindow(window);
        return 1;
    }
    termole_session_options session_options = options->session;
    session_options.width_policy = options->config.width_policy;
    session_options.light_theme = options->config.light;
    termole_color_defaults colors = config_colors(&options->config);
    session_options.colors = &colors;
    session_options.cursor_default = config_cursor_code(&options->config);
    session_options.shell_events = options->host && *options->host;
    session_options.scrollback_lines = options->config.scrollback_lines;
    session_options.disable_alternate_scroll = options->config.disable_alternate_scroll;
    if (!session_options.columns)
        session_options.columns = (uint16_t)env_int(L"TERMOLE_CGUI_COLUMNS", 80);
    if (!session_options.rows)
        session_options.rows = (uint16_t)env_int(L"TERMOLE_CGUI_ROWS", 24);
    termole_cview_options view_options = TERMOLE_CVIEW_OPTIONS_INIT;
    wchar_t font[64];
    env_text(L"TERMOLE_CGUI_FONT", font, sizeof(font) / sizeof(font[0]));
    view_options.font_family = options->font ? options->font : (font[0] ? font : L"Consolas");
    const int fallback_size = env_int(L"TERMOLE_CGUI_FONT_SIZE", 0);
    bool default_size=!options->legacy.enabled && (fallback_size<8 || fallback_size>96);
    termole_face_sizes faces=options->config.face_sizes;
    if (default_size && !options->font_size && !options->config.points) default_face_size(&faces);
    view_options.font_size = options->font_size ? options->font_size :
        (uint32_t)(fallback_size >= 8 && fallback_size <= 96 ? fallback_size : 20);
    wchar_t theme[16];
    env_text(L"TERMOLE_CGUI_THEME", theme, sizeof(theme) / sizeof(theme[0]));
    view_options.tui = options->session.tui != NULL;
    view_options.theme = options->theme ? options->theme == TERMOLE_THEME_LIGHT :
        wcscmp(theme, L"light") == 0;
    // The v0.1.1 launcher measured the outer frame in 96-DPI units.
    // Keep per-monitor rendering and convert only that launcher's dimensions.
    if (options->legacy.enabled) {
        UINT dpi=GetDpiForWindow(window);
        if (!SetWindowPos(window,NULL,0,0,MulDiv(width,dpi,96),MulDiv(height,dpi,96),
                          SWP_NOZORDER|SWP_NOMOVE|SWP_NOACTIVATE)) {
            DestroyWindow(window);
            return 1;
        }
    }
    HMONITOR monitor = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
    termole_gdi_renderer *prepared=NULL;
    {
        const startup_config *cfg=&options->config;
        UINT dpi=GetDpiForWindow(window);
        double base=cfg->points ? cfg->points*96.0/72 : view_options.font_size;
        UINT font_dpi=termole_gdi_font_dpi(window,dpi,&cfg->face_sizes);
        prepared=termole_gdi_create_sized(view_options.font_family,
            termole_font_pixels(cfg->zoom,base,font_dpi),view_options.theme,&faces,cfg->zoom,font_dpi);
        if (!prepared) { DestroyWindow(window); return 1; }
    }
    if (use_grid || options->config.client_width) {
        const startup_config *cfg=&options->config;
        UINT dpi=GetDpiForWindow(window);
        bool pixels=cfg->client_width!=0;
        RECT area;
        grid_layout layout;
        if (!grid_scale(cfg->layout,dpi,&layout) ||
            !termole_gdi_client_rect(prepared,layout,dpi,pixels,
                pixels ? cfg->client_width : session_options.columns,
                pixels ? cfg->client_height : session_options.rows,&area)) {
            app_log(APP_ERROR,"termen: invalid initial client size (expected 1..32767 pixels per side)\n");
            termole_gdi_destroy(prepared);
            DestroyWindow(window);
            return 1;
        }
        if (!AdjustWindowRectExForDpi(&area,(DWORD)GetWindowLongPtrW(window,GWL_STYLE),FALSE,
                                      (DWORD)GetWindowLongPtrW(window,GWL_EXSTYLE),dpi) ||
            !SetWindowPos(window,NULL,0,0,area.right-area.left,area.bottom-area.top,
                          SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE) || !GetClientRect(window,&area)) {
            termole_gdi_destroy(prepared);
            DestroyWindow(window);
            return 1;
        }
        if (pixels) {
            session_options.columns=grid_cells(area.right-grid_horizontal(layout),(int)termole_gdi_cell_width(prepared));
            session_options.rows=grid_cells(area.bottom-grid_window_height(layout),(int)termole_gdi_cell_height(prepared));
        }
    }
    // The caller can exit while the startup script or window initialization runs.
    if (pipe_caller_gone()) {
        termole_gdi_destroy(prepared);
        DestroyWindow(window);
        return 1;
    }
    /* The child may emit Sixel before the view's first WM_SIZE. */
    vt_graphics_config graphics=config_graphics(&options->config);
    graphics.initial_cell_width=(uint16_t)termole_gdi_cell_width(prepared);
    graphics.initial_cell_height=(uint16_t)termole_gdi_cell_height(prepared);
    if (termole_create_tray_session(&session_options, &g_session, options->config.login_shell && !session_options.stdin_handle && !session_options.tui,graphics,hosted_mode,options->config.allow_focused_notifications) != TERMOLE_STATUS_OK) {
        termole_gdi_destroy(prepared);
        app_log(APP_ERROR,"termen: %s\n", termole_last_error());
        DestroyWindow(window);
        return 1;
    }
    if (termole_session_set_word_delimiters(g_session,config_word_delimiters(&options->config))!=TERMOLE_STATUS_OK) {
        termole_gdi_destroy(prepared);
        termole_session_destroy(g_session);
        g_session=NULL;
        DestroyWindow(window);
        return 1;
    }
    view_options.style = options->config.style;
    view_options.font_points = options->config.points;
    view_options.foreground = options->config.has_foreground ? options->config.foreground : UINT32_MAX;
    view_options.background = options->config.has_background ? options->config.background : UINT32_MAX;
    if (cview_create_layout(window, g_session, &view_options, &options->config.layout, &faces, &prepared, &g_view) != TERMOLE_STATUS_OK) {
        termole_gdi_destroy(prepared);
        app_log(APP_ERROR,"termen: cannot create window\n");
        termole_session_destroy(g_session);
        g_session=NULL;
        DestroyWindow(window);
        return 1;
    }

    cview_background(g_view,options->config.effect);
    if (options->plugins) cview_selection_menu(g_view,plugins_menu,options->plugins);
    termole_cview_set_shortcuts(g_view,&options->config.shortcuts);
    cview_mouse_bindings(g_view,&options->config.mouse);
    cview_touch_delay(g_view,options->config.long_press_delay);
    termole_cview_set_selection_target(g_view, options->config.selection_target);
    cview_osc52_policy(g_view,options->config.osc52);
    termole_cview_hide_when_typing(g_view,options->config.hide_when_typing);
    termole_cview_set_scroll_multiplier(g_view, options->config.scroll_multiplier);
    position_canvas(window);
    if ((!hosted_mode && !share_listen())) {
        termole_cview_destroy(g_view);
        g_view=NULL;
        termole_session_destroy(g_session);
        g_session=NULL;
        DestroyWindow(window);
        return 1;
    }
    if (options->legacy.center) {
        MONITORINFO info={.cbSize=sizeof info};
        RECT rect;
        if (GetMonitorInfoW(monitor,&info) && GetWindowRect(window,&rect)) {
            RECT area=info.rcWork;
            SetWindowPos(window,NULL,(area.left+area.right-rect.right+rect.left)/2,
                (area.top+area.bottom-rect.bottom+rect.top)/2,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
        }
    }
    if (options->legacy.opacity && options->legacy.opacity<100) {
        SetWindowLongPtrW(window,GWL_EXSTYLE,GetWindowLongPtrW(window,GWL_EXSTYLE)|WS_EX_LAYERED);
        SetLayeredWindowAttributes(window,0,(BYTE)((options->legacy.opacity*255+50)/100),LWA_ALPHA);
    }
    place_initial_window(window, monitor);
    if (options->legacy.has_x || options->legacy.has_y) {
        RECT rect;
        if (GetWindowRect(window,&rect))
            SetWindowPos(window,NULL,options->legacy.has_x ? options->legacy.x : rect.left,
                options->legacy.has_y ? options->legacy.y : rect.top,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
    }
    update_pixels(window);
    ShowWindow(window, show);
    if (show!=SW_HIDE && !IsIconic(window)) {
        if (options->config.initial_mode==START_FULLSCREEN) toggle_fullscreen(window,&fullscreen);
        else if (options->config.initial_mode==START_MAXIMIZED) ShowWindow(window,SW_MAXIMIZE);
    }
    SetWindowLongPtrW(window,GWLP_USERDATA,options->hold ? HOLD_OUTPUT : options->keep_failed ? KEEP_FAILED : CLOSE_ON_EXIT);
    if (!SetTimer(window, 1, 50, NULL)) {
        termole_cview_destroy(g_view);
        g_view=NULL;
        termole_session_destroy(g_session);
        g_session=NULL;
        DestroyWindow(window);
        return 1;
    }
    if (show != SW_HIDE) SetFocus(termole_cview_hwnd(g_view));
    script_host *host=options->host ? *options->host : NULL;
    uint16_t cols=0,rows=0;
    termole_session_get_size(g_session,&cols,&rows);
    bool focused=GetFocus()==termole_cview_hwnd(g_view);
    startup_config current = options->config;
    current.face_sizes=faces;
    if (!view_options.tui) {
        cview_regex_rules(g_view,&current.rules,current.confirmations[CONFIRM_COMMAND]);
        cview_url_programs(g_view,current.confirmations[CONFIRM_URL],current.confirmations[CONFIRM_LAUNCHER]);
        cview_paste_program(g_view,current.confirmations[CONFIRM_PASTE]);
        cview_osc52_programs(g_view,current.confirmations[CONFIRM_CLIPBOARD],current.confirmations[CONFIRM_PRIMARY]);
    }
    bell_state bell={0};
    cview_url_handler(g_view,open_url,&bell,current.url_launch);
    bool app_override=false;
    script_window endpoint={.wake_window=window,.session=g_session,.visible_text=visible_text,
        .clipboard_context=g_view,.clipboard_write=cview_script_copy,
        .pipe=options->session.stdin_handle ||
        (options->session.tui && options->session.tui->pipe_io)};
    reload_window request;
    reload_attach(&request,!options->legacy.enabled && !options->profile_active &&
        (options->path || options->script || current.file_loaded || current.override_count));
    script_bind(host,&current);
    termole_cview_set_key_handler(g_view,host ? script_shortcut : NULL,host);
    emit_window(host,"ready",cols,rows);
    if (hosted_mode && hosted_mode->streams) hosted_mode->inherited(hosted_mode->context);
    app_log(APP_INFO,"termen: %s started\n",(options->session.stdin_handle || (options->session.tui && options->session.tui->pipe_io)) ? "pipe" : "terminal");
    if (hosted_mode && hosted_mode->detach_ready) hosted_mode->detach_ready(hosted_mode->context);
    wchar_t dynamic_title[2049] = {0};
    wchar_t initial_title[1024];
    GetWindowTextW(window, initial_title, 1024);
    MSG message;
    tray_state tray={.config=&current,.window=window,.session=g_session,
                     .notify=options->notify_icon ? options->notify_icon : Shell_NotifyIconW};
    ULONGLONG smoke_end=options->legacy.smoke ? GetTickCount64()+1200 : 0;
    HANDLE render_timer=CreateWaitableTimerExW(NULL,NULL,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_ALL_ACCESS);
    if (!render_timer) render_timer=CreateWaitableTimerW(NULL,FALSE,NULL);
    HWND canvas=termole_cview_hwnd(g_view);
    termole_view_delay(g_session,canvas,true,current.render_lower_ns,current.render_upper_ns);
    bool waiting=false;
    bool service_messages=false;
    for (;;) {
        startup_config next;
        enum script_update update=SCRIPT_NONE;
        if (IsWindow(window) &&
            !(service_messages && PeekMessageW(&message,NULL,0,0,PM_NOREMOVE))) {
            const script_io io={g_view,script_snapshot,termole_free,script_input,script_select,hosted_mode!=NULL,
                                .info=script_metadata,.visible=IsWindowVisible(window) && !IsIconic(window),.window=&endpoint};
            termole_shell_batch batch;
            cview_script_read(g_view,&endpoint.readback);
            cview_osc52_pump(g_view);
            termole_session_take_shell_events(g_session,&batch);
            char id[TERMOLE_APP_ID_BYTES];
            if (termole_session_take_app_id(g_session,id)) {
                if (set_window_app_id(window,*id ? id : current.app_id)) app_override=*id!=0;
                else app_log(APP_ERROR,"termen: cannot apply OSC 176\n");
            }
            bool active=GetFocus()==termole_cview_hwnd(g_view);
            uint64_t now=GetTickCount64();
            termole_cview_set_pointer(g_view,batch.pointer_shape);
            unsigned effects=alert_update(&bell,&current,&batch,active,now);
            bool visible=IsWindowVisible(window) && !IsIconic(window);
            if (tray.shown && (current.disable_notifications ||
                !termole_notification_allowed(&tray.message,!current.allow_focused_notifications,active,visible)))
                tray_clear(&tray,true);
            int selected=bell_filter(&bell,&current,&batch,effects,active,visible,now);
            tray.host=host;
            tray_update(&tray,&batch,selected);
            bell_dispatch(&bell,&current,effects);
            if (effects&BELL_SOUND) MessageBeep(MB_OK);
            if (effects&BELL_URGENT) {
                FLASHWINFO info={sizeof info,window,FLASHW_TRAY,3,0};
                FlashWindowEx(&info);
            }
            if (effects&BELL_REDRAW) termole_cview_set_flash(g_view,bell.flash_until ? config_flash(&current) : 0);
            script_shell_events(host,&batch,cols,rows);
            script_tick(host,&io);
            if (script_window_closing(&endpoint)) {
                SendMessageW(window,WM_CLOSE,0,0);
                break;
            }
            initial_window_mode mode;
            char *launch=script_window_launch(&endpoint);
            if (launch) {
                char uri[TERMOLE_DIRECTORY_URI_CAPACITY];
                if (!termole_session_directory_uri(g_session,uri,sizeof uri)) uri[0]=0;
                if (!spawn_terminal(&bell,&current,uri,options->path,NULL,options->grid,options->grid_pixels,
                                    options->mode_override,hosted_mode ? server_spawn : NULL,launch))
                    app_log(APP_ERROR,"termen: cannot open new terminal\n");
                free(launch);
            }
            if (script_window_take(&endpoint,&mode)) {
                if (IsIconic(window)) ShowWindow(window,SW_RESTORE);
                if (fullscreen.active!=(mode==START_FULLSCREEN)) toggle_fullscreen(window,&fullscreen);
                if (mode!=START_FULLSCREEN && !!IsZoomed(window)!=(mode==START_MAXIMIZED))
                    ShowWindow(window,mode==START_MAXIMIZED ? SW_MAXIMIZE : SW_RESTORE);
            }
            update=script_take(host,&next);
        }
        bool remote=update==SCRIPT_NONE && IsWindow(window) && reload_take(&request);
        if (remote) update=SCRIPT_RELOAD;
        service_messages=update!=SCRIPT_NONE;
        if (service_messages) {
            message=(MSG){termole_cview_hwnd(g_view),TERMOLE_CVIEW_ACTION,ACTION_RELOAD,0};
        } else {
            if (host || waiting) {
                HANDLE handles[1+SCRIPT_HTTP_LIMIT+SCRIPT_PROCESS_LIMIT];
                handles[0]=render_timer;
                DWORD count=waiting ? 1 : 0;
                unsigned requests=script_http_handles(host,handles+count);
                requests+=script_stream_handles(host,handles+count+requests);
                DWORD wait=MsgWaitForMultipleObjectsEx(count+requests,handles,
                                                       (DWORD)script_wait(host,INT32_MAX),QS_ALLINPUT,MWMO_INPUTAVAILABLE);
                if (waiting && wait==WAIT_OBJECT_0) {
                    TRACE_TIME(wake);
                    TRACE_SPAN("batch_wake",wake,wake,0);
                    waiting=render_arm(render_timer,termole_view_delay(g_session,canvas,false,0,0));
                    if (!waiting && IsWindow(canvas)) {
#ifdef TERMOLE_GPU_GLYPHS
                        // A delayed output notification is still an internal paint.
                        // Preserve any real exposure already queued by the window manager.
                        if (!RedrawWindow(canvas,NULL,NULL,RDW_INTERNALPAINT|RDW_NOCHILDREN|RDW_UPDATENOW))
                            InvalidateRect(canvas,NULL,FALSE);
#else
                        RedrawWindow(canvas,NULL,NULL,RDW_INVALIDATE|RDW_UPDATENOW);
#endif
                    }
                    continue;
                }
                if (wait==WAIT_TIMEOUT) continue;
                if (wait==WAIT_FAILED) break;
                if (!PeekMessageW(&message,NULL,0,0,PM_REMOVE)) continue;
                if (message.message==WM_QUIT) break;
            } else if (GetMessageW(&message,NULL,0,0)<=0) break;
        }
        if (message.hwnd==canvas && message.message==TERMOLE_VIEW_OUTPUT) {
            TRACE_TIME(output);
            TRACE_SPAN("output_notice",output,output,0);
            waiting=render_arm(render_timer,termole_view_delay(g_session,canvas,false,0,0));
            if (waiting) continue;
        }
        if (waiting && message.hwnd==canvas && message.message==WM_PAINT) {
            CancelWaitableTimer(render_timer);
            waiting=false;
        }
        if (message.message==TERMOLE_TRAY_DISPATCH && message.hwnd==window) {
            tray_event(&tray,host,message.wParam,message.lParam);
            continue;
        }
        if (message.message == WM_TIMER && message.hwnd == window) {
            if (smoke_end && GetTickCount64()>=smoke_end) {
                smoke_end=0;
                PostMessageW(window,WM_CLOSE,0,0);
            }
            if (host) {
                uint16_t c=0,r=0;
                if (termole_session_get_size(g_session,&c,&r)==TERMOLE_STATUS_OK && (c!=cols || r!=rows)) {
                    cols=c;
                    rows=r;
                    emit_window(host,"resize",cols,rows);
                }
                bool active=GetFocus()==termole_cview_hwnd(g_view);
                if (active!=focused) emit_window(host,active ? "focus" : "blur",cols,rows);
                focused=active;
            }
            termole_event event = TERMOLE_EVENT_INIT;
            bool changed = false;
            while (termole_session_poll_event(g_session, &event) == TERMOLE_STATUS_OK) {
                if (event.type == TERMOLE_EVENT_TITLE_CHANGED) {
                    if (!event.text || !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                            event.text, -1, dynamic_title, 2049)) dynamic_title[0] = 0;
                    changed = true;
                }
                termole_free(event.text);
                event.text = NULL;
            }
            if (changed && !current.locked_title)
                SetWindowTextW(window, dynamic_title[0] ? dynamic_title : initial_title);
        }
        if (message.message==TERMOLE_CVIEW_ACTION && message.hwnd==termole_cview_hwnd(g_view)) {
            enum config_action action=(enum config_action)message.wParam;
            if ((options->legacy.enabled || options->profile_active) && action==ACTION_RELOAD) continue;
            if (action==ACTION_QUIT) { PostMessageW(window,WM_CLOSE,0,0); continue; }
            if (termole_pipe_action(action)) {
                size_t size=0;
                char *data=NULL;
                unsigned source=termole_pipe_source(action);
                /* v0.1.1 [pipe.scrollback] excludes the live screen. */
                if (options->profile_active && source==SCRIPT_SCROLLBACK)
                    termole_session_get_scrollback_text(g_session,&data,&size);
                else if (options->profile_active && source==SCRIPT_SELECTED)
                    cview_legacy_selection(g_view,&data,&size);
                else data=script_snapshot(g_view,(enum script_text)source,&size);
                char uri[TERMOLE_DIRECTORY_URI_CAPACITY];
                if (!termole_session_directory_uri(g_session,uri,sizeof uri)) uri[0]=0;
                const char *command=config_pipe_command(&current,action);
                char shell[TERMOLE_PIPE_BYTES+MAX_PATH*4+32];
                if (options->profile_active && command) {
                    /* v0.1.1 [pipe.*] commands use the Windows shell. */
                    wchar_t dir[MAX_PATH];
                    char system_dir[MAX_PATH*4];
                    UINT n=GetSystemDirectoryW(dir,MAX_PATH);
                    if (!n || n>=MAX_PATH ||
                        !WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,dir,-1,system_dir,sizeof system_dir,NULL,NULL)) {
                        termole_free(data);
                        continue;
                    }
                    snprintf(shell,sizeof shell,"\"%s\\cmd.exe\" /d /s /c \"%s\"",system_dir,command);
                    command=shell;
                }
                pipe_jobs_send(&bell.pipes,command,data,size,&current,uri);
                termole_free(data);
                continue;
            }
            if (action==ACTION_SPAWN_TERMINAL) {
                char uri[TERMOLE_DIRECTORY_URI_CAPACITY];
                if (!termole_session_directory_uri(g_session,uri,sizeof uri)) uri[0]=0;
                if (!spawn_terminal(&bell,&current,uri,options->path,options->script,options->grid,options->grid_pixels,options->mode_override,hosted_mode ? server_spawn : NULL,NULL))
                    app_log(APP_ERROR,"termen: cannot open new terminal\n");
                continue;
            }
            script_host *replacement=NULL;
            bool zooming=false;
            if (action!=ACTION_RELOAD) {
                next=current;
                zooming=config_zoom_action(&next,action,termole_gdi_font_dpi(window,GetDpiForWindow(window),&next.face_sizes),
                    fallback_size>=8 && fallback_size<=96 ? (unsigned)fallback_size : 20);
                if (!zooming && !config_theme_action(&next,action)) continue;
            } else if (update!=SCRIPT_SETTINGS && !config_prepare_live(options->path,options->script,options->directory,&current,&next,host,&replacement)) {
                if (remote) { reload_vote(&request,false); reload_done(&request,false); }
                continue;
            }
            wchar_t new_title[1024], new_font[256];
            if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, next.title, -1, new_title, 1024) ||
                !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, next.families, -1, new_font, 256)) {
                if (remote) { reload_vote(&request,false); reload_done(&request,false); }
                script_close(replacement);
                continue;
            }
            termole_cview_options style = TERMOLE_CVIEW_OPTIONS_INIT;
            style.theme = view_options.theme;
            style.font_family = new_font[0] ? new_font : (font[0] ? font : L"Consolas");
            style.font_size = next.pixels ? (int)next.pixels :
                (fallback_size >= 8 && fallback_size <= 96 ? fallback_size : 20);
            style.style = next.style;
            style.font_points = next.points;
            if (default_size && !next.pixels && !next.points) default_face_size(&next.face_sizes);
            style.foreground = next.has_foreground ? next.foreground : UINT32_MAX;
            style.background = next.has_background ? next.background : UINT32_MAX;
            bool change_id=!app_override && strcmp(current.app_id,next.app_id)!=0;
            if (change_id && !set_window_app_id(window,next.app_id)) {
                if (remote) { reload_vote(&request,false); reload_done(&request,false); }
                script_close(replacement);
                app_log(APP_ERROR,"termen: cannot reload app-id\n");
                continue;
            }
            if (cview_commit_layout(g_view,&style,&next.layout,&next.face_sizes,next.zoom,
                                    next.resize_keep_grid && !fullscreen.active,remote ? approve_reload : NULL,&request) != TERMOLE_STATUS_OK) {
                bool rejected=remote && !request.preparing;
                if (remote && !rejected) reload_vote(&request,false);
                script_close(replacement);
                if (change_id) set_window_app_id(window,current.app_id);
                if (remote) reload_done(&request,false);
                if (!rejected) app_log(APP_ERROR,"termen: reload failed (FontMetrics)\n");
                continue;
            }
            if (termole_session_set_word_delimiters(g_session,config_word_delimiters(&next))!=TERMOLE_STATUS_OK)
                app_log(APP_ERROR,"termen: cannot reload word delimiters\n");
            termole_session_set_cursor_default(g_session,config_cursor_code(&next));
            cview_background(g_view,next.effect);
            termole_tray_colors(g_session,config_colors(&next),config_graphics(&next));
            if (action!=ACTION_RELOAD || update==SCRIPT_SETTINGS)
                termole_session_set_light_theme(g_session,next.light);
            termole_tray_allow_focused_notifications(g_session,next.allow_focused_notifications);
            if (action!=ACTION_RELOAD) {
                current = next;
                continue;
            }
            wcscpy(initial_title, next.has_title ? new_title : title);
            SetWindowTextW(window, !next.locked_title && dynamic_title[0] ? dynamic_title : initial_title);
            if (memcmp(&current.width_policy, &next.width_policy, sizeof next.width_policy))
                termole_session_set_width(g_session, next.width_policy);
            if (current.disable_alternate_scroll != next.disable_alternate_scroll)
                termole_session_set_alternate_scroll(g_session, !next.disable_alternate_scroll);
            if (waiting) {
                CancelWaitableTimer(render_timer);
                waiting=false;
                InvalidateRect(canvas,NULL,FALSE);
            }
            termole_view_delay(g_session,canvas,true,next.render_lower_ns,next.render_upper_ns);
            termole_cview_set_shortcuts(g_view,&next.shortcuts);
            cview_mouse_bindings(g_view,&next.mouse);
            cview_touch_delay(g_view,next.long_press_delay);
            termole_cview_set_selection_target(g_view, next.selection_target);
            cview_osc52_policy(g_view,next.osc52);
            termole_cview_hide_when_typing(g_view,next.hide_when_typing);
            termole_cview_set_scroll_multiplier(g_view, next.scroll_multiplier);
            configure_frame(&next,options->borderless);
            sync_frame(window,next.resize_keep_grid);
            apply_native_frame(window,&next);
            position_canvas(window);
            tray_reconfigure(&tray,&next);
            current = next;
            if (update==SCRIPT_SETTINGS) continue;
            termole_cview_set_key_handler(g_view,replacement ? script_shortcut : NULL,replacement);
            if (!tray.helper.active) tray_clear(&tray,true);
            else tray.scripted=false;
            script_transfer_streams(host,replacement);
            script_close(host);
            host=replacement;
            termole_session_reset_shell_events(g_session,host!=NULL);
            script_clear_shared(host);
            if (hosted_mode) {
                if (remote) reload_clear_once(script_clear_server);
                else if (endpoint.id) script_clear_server(endpoint.id);
            }
            script_bind(host,&current);
            if (options->host) *options->host=host;
            // A child can answer the theme report immediately with OSC 133.
            // Publish only after installing the width policy and resetting the event queue.
            termole_session_set_light_theme(g_session,next.light);
            termole_session_get_size(g_session,&cols,&rows);
            emit_window(host,"reload",cols,rows);
            if (remote) reload_done(&request,true);
            continue;
        }
        if ((message.message == WM_KEYDOWN || message.message == WM_LBUTTONDOWN ||
             message.message == WM_LBUTTONUP || message.message == WM_MOUSEMOVE) && message.hwnd == window &&
            options->session.tui && g_view && !caption.pressed) message.hwnd = termole_cview_hwnd(g_view);
        if (termole_cview_filter_key(g_view, &message)) continue;
        // Injected keydowns may lack a scan code. The view already sends
        // these keys on keydown, and cannot identify a translated WM_CHAR
        // without that scan code. Preserve directly injected WM_CHAR input.
        if (!(message.message==WM_KEYDOWN && g_view &&
              message.hwnd==termole_cview_hwnd(g_view) && !(message.lParam&0xff0000) &&
              (message.wParam==VK_TAB || message.wParam==VK_RETURN ||
               message.wParam==VK_BACK || message.wParam==VK_ESCAPE)))
            TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    reload_detach(&request);
    script_window_close(&endpoint);
    if (render_timer) CloseHandle(render_timer);
    tray_clear(&tray,false);
    bell_close(&bell);
    if (!options->host) script_close(host);
    termole_cview_destroy(g_view);
    g_view = NULL;
    int32_t code = 1;
    /* A completed child owns its exit code even when held open. */
    if (termole_session_get_exit_code(g_session,&code)==TERMOLE_STATUS_INVALID_STATE && closed_by_user)
        code=130;
    termole_session_destroy(g_session);
    g_session = NULL;
    return options->legacy.enabled && closed_by_user ? 0 : code;
}


static int run_cli(int argc,wchar_t **argv,cli_options *cli)
{
    termole_cgui_options options = { .session = TERMOLE_SESSION_OPTIONS_INIT };
    options.host=&cli->host;
    options.legacy=cli->legacy;
    options.profile_active=cli->profile.active;
    if (cli->profile.plugins.count) options.plugins=&cli->profile.plugins;
    if (cli->legacy.enabled) {
        options.width=(int)cli->legacy.width;
        options.height=(int)cli->legacy.height;
        options.theme=cli->config.light ? TERMOLE_THEME_LIGHT : TERMOLE_THEME_DARK;
    }
    options.config = cli->config;
    options.session.environment = cli->environment;
    options.session.environment_count = (uint32_t)cli->environment_count;
    if (cli->config.has_directory) options.session.working_directory=cli->config.directory;
    options.borderless = cli->borderless;
    options.keep_failed = cli->keep_failed;
    options.hold = cli->hold;
    options.path = cli->path;
    options.script = cli->script;
    options.directory = cli->directory;
    options.grid = cli->grid;
    options.grid_pixels = cli->grid_pixels;
    options.mode_override = cli->mode_override;
    wchar_t title[1024], family[256];
    if (cli->config.has_title) {
        if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, cli->config.title, -1, title, 1024)) return 2;
        options.title = title;
    }
    if (cli->config.families[0]) {
        if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, cli->config.families, -1, family, 256)) return 2;
        options.font = family;
    }
    options.font_size = cli->config.pixels;
    if (cli->profile.active && !options.font_size && !cli->config.points)
        options.font_size=16; /* Match the ABI 3 View's default DIP size. */
    if (cli->config.has_size || cli->legacy.enabled) {
        options.session.columns = cli->config.columns;
        options.session.rows = cli->config.rows;
    }
    if (cli->tui.path) options.session.tui = &cli->tui;
    if (!cli->tui.path && cli->pipe_io) {
        void *const *streams=hosted_mode ? hosted_mode->streams : NULL;
        options.session.stdin_handle = streams ? streams[0] : GetStdHandle(STD_INPUT_HANDLE);
        options.session.stdout_handle = streams ? streams[1] : GetStdHandle(STD_OUTPUT_HANDLE);
        if (!options.session.stdin_handle || !options.session.stdout_handle) return 1;
        if (cli->pipe_error) {
            options.session.stderr_handle = streams ? streams[2] : GetStdHandle(STD_ERROR_HANDLE);
            if (!options.session.stderr_handle) return 1;
        }
    }
    wchar_t shell[4096];
    wchar_t **shell_args = NULL;
    if (cli->first==argc && cli->profile.program[0]) {
        options.session.program=cli->profile.program;
        options.session.arguments=cli->profile.args;
        options.session.argument_count=cli->profile.count;
    } else if (!cli->tui.path && cli->first == argc && cli->config.shell[0]) {
        int count = 0;
        if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, cli->config.shell, -1, shell, 4096)) return 2;
        if (cli->config.login_shell) {
            wchar_t *start=shell+wcsspn(shell,L" \t");
            if (!*start) return 2;
            if (*start==L'"') {
                wchar_t *end=wcschr(start+1,L'"');
                if (!end || end==start+1 || (end[1] && end[1]!=L' ' && end[1]!=L'\t')) return 2;
            }
            memmove(shell,start,(wcslen(start)+1)*sizeof *shell);
        }
        shell_args = CommandLineToArgvW(shell, &count);
        if (!shell_args || !count) return 2;
        options.session.program = shell_args[0];
        /* Resolve only the executable. Reassembling the tokens strips quotes
           that cmd.exe needs for SET, redirection and command chaining. */
        options.session.command_line = shell;
    }
    if (!cli->tui.path && (cli->legacy.program || cli->first < argc)) {
        options.session.program = cli->legacy.program ? cli->legacy.program : argv[cli->first++];
        options.session.arguments = (const wchar_t* const*)(argv + cli->first);
        options.session.argument_count = (uint32_t)(argc - cli->first);
    }
    STARTUPINFOW startup = {0};
    GetStartupInfoW(&startup);
    int show = startup.dwFlags & STARTF_USESHOWWINDOW ? startup.wShowWindow : SW_SHOWNORMAL;
    if (!hosted_mode && cli->pipe_io) {
        pipe_caller=win_pipe_caller();
        if (!pipe_caller) {
            if (shell_args) LocalFree(shell_args);
            return 1;
        }
    }
    int result = termole_cgui_run(GetModuleHandleW(NULL), &options, show);
    if (pipe_caller) {
        CloseHandle(pipe_caller);
        pipe_caller=NULL;
    }
    if (!hosted_mode) share_stop();
    if (shell_args) LocalFree(shell_args);
    return result;
}

static int window_entry(int argc,wchar_t **argv)
{
    cli_options *cli=calloc(1,sizeof *cli);
    if (!cli) return 1;
    int status=parse_cli(argc,argv,cli);
    if (cli->launch_window) {
        status=run_cli(argc,argv,cli);
        free(cli->owned_environment);
        script_close(cli->host);
    }
    plugins_close(&cli->profile.plugins);
    free(cli);
    return status;
}

static int hosted_window(int argc,cli_char **argv,const hosted_io *io)
{
    hosted_mode=io;
    config_client_directory(io->client_directory);
    tui_set_host(io);
    int result=window_entry(argc,argv);
    tui_set_host(NULL);
    config_client_directory(NULL);
    hosted_mode=NULL;
    return result;
}

int wmain(int argc,wchar_t **argv)
{
    // The detached manifest avoids allocating a console when Explorer launches
    // us. Reconnect to a calling shell without losing its redirected streams.
    const DWORD ids[]={STD_INPUT_HANDLE,STD_OUTPUT_HANDLE,STD_ERROR_HANDLE};
    HANDLE saved[3]={0};
    for (unsigned i=0;i<3;++i) {
        HANDLE h=GetStdHandle(ids[i]);
        if (h && h!=INVALID_HANDLE_VALUE && GetFileType(h)!=FILE_TYPE_UNKNOWN) saved[i]=h;
    }
    if (AttachConsole(ATTACH_PARENT_PROCESS))
        for (unsigned i=0;i<3;++i) if (saved[i]) SetStdHandle(ids[i],saved[i]);
    app_log_begin_pipe();
    int status=window_entry(argc,argv);
    app_log_finish_pipe();
    return status;
}
