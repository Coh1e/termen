#include "tray.h"
#include "session/tray_session.h"
#include <string.h>
#include <stdio.h>
#include <wchar.h>

static void wide(wchar_t *dest,int count,const char *text)
{
    if (!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text,-1,dest,count)) dest[0]=0;
}

static void activate(tray_state *tray,script_host *host);

static void dismiss(tray_state *tray,bool report,bool clicked,bool close_remote)
{
    if (!tray->shown) return;
    tray->shown=false;
    tray->deadline=0;
    termole_session_active_notification(tray->session,NULL);
    NOTIFYICONDATAW icon={.cbSize=sizeof icon,.hWnd=tray->window,.uID=tray->id};
    if (tray->helper.active) notice_stop(&tray->helper,NULL,tray->config,close_remote);
    else tray->notify(NIM_DELETE,&icon);
    if (report) {
        char response[320];
        size_t length=termole_notification_response(&tray->message,clicked,tray->message.button,response);
        if (length) termole_session_write(tray->session,response,length);
    }
}

void tray_clear(tray_state *tray,bool report)
{
    dismiss(tray,report,false,true);
}

void tray_reconfigure(tray_state *tray,const startup_config *next)
{
    /* Retire with the original command, environment and working directory. */
    if (tray->helper.active && !notice_same_backend(tray->config,next)) tray_clear(tray,true);
}

static void show(tray_state *tray,const termole_notification *message,bool scripted)
{
    bool replacing=tray->helper.active && *message->id && !strcmp(message->id,tray->message.id);
    uint32_t previous=replacing ? tray->helper.reply.id : 0;
    dismiss(tray,true,false,!replacing);
    if (!++tray->id) ++tray->id;
    NOTIFYICONDATAW icon={.cbSize=sizeof icon,.hWnd=tray->window,.uID=tray->id,
        .uFlags=NIF_ICON|NIF_MESSAGE|NIF_INFO|NIF_TIP,.uCallbackMessage=TERMOLE_TRAY_EVENT};
    icon.hIcon=LoadIconW(NULL,IDI_APPLICATION);
    wcscpy(icon.szTip,L"Termole");
    wide(icon.szInfoTitle,ARRAYSIZE(icon.szInfoTitle),*message->body && *message->title ? message->title : "Termole");
    wide(icon.szInfo,ARRAYSIZE(icon.szInfo),*message->body ? message->body : message->title);
    icon.dwInfoFlags=message->urgency==2 ? NIIF_ERROR : NIIF_INFO;
    if (!*message->sound_name || !strcmp(message->sound_name,"silent")) icon.dwInfoFlags|=NIIF_NOSOUND;
    if (tray->config && *tray->config->notice_command) {
        wchar_t title[2049]={0};
        char window[8193]={0};
        GetWindowTextW(tray->window,title,2049);
        WideCharToMultiByte(CP_UTF8,0,title,-1,window,sizeof window,NULL,NULL);
        if (!notice_start(&tray->helper,tray->config,message,window,previous)) return;
    } else if (!tray->notify(NIM_ADD,&icon)) return;
    tray->message=*message;
    tray->shown=true;
    uint64_t delay=message->timeout_ms<0 ? 30000 : (uint64_t)message->timeout_ms;
    tray->deadline=delay ? GetTickCount64()+delay : 0;
    tray->scripted=scripted;
    termole_session_active_notification(tray->session,message);
}

typedef struct {
    tray_state *tray;
    const termole_shell_batch *batch;
    int selected;
} tray_batch;

static void apply_event(void *context,enum tray_action action,unsigned index,
                        const char *data,size_t length)
{
    tray_batch *b=context;
    tray_state *tray=b->tray;
    const char *active=*tray->message.id ? tray->message.id : "0";
    switch (action) {
    case TRAY_SHOW:
        if (b->selected>=0 && index==(unsigned)b->selected) {
            show(tray,&b->batch->notifications[index],index>=b->batch->script_start);
            b->selected=-1;
        }
        break;
    case TRAY_RESET:
        tray_clear(tray,false);
        break;
    case TRAY_ALIVE: {
        char reply[320];
        int n=snprintf(reply,sizeof reply,"\033]99;i=%s:p=alive;%s\033\\",
                       length ? data : "0",tray->shown ? active : "");
        if (n>0 && (size_t)n<sizeof reply) termole_session_write(tray->session,reply,(size_t)n);
        break;
    }
    case TRAY_CLOSE:
        if (tray->shown && !strcmp(active,data)) tray_clear(tray,true);
        break;
    case TRAY_REPLY:
        termole_session_write(tray->session,data,length);
        break;
    }
}

void tray_update(tray_state *tray,const termole_shell_batch *batch,int selected)
{
    tray_batch events={tray,batch,selected};
    termole_dispatch_tray(tray->session,apply_event,&events);
    // A local bell notification has no corresponding VT event.
    if (events.selected>=0) show(tray,&batch->notifications[selected],selected>=batch->script_start);
    if (tray->deadline && GetTickCount64()>=tray->deadline) tray_clear(tray,true);
    if (tray->helper.active) {
        int action=notice_poll(&tray->helper,tray->message.button_count);
        if (action==-2) tray_clear(tray,true);
        if (action>=0) {
            tray->message.button=(uint8_t)action;
            activate(tray,tray->host);
        }
    }
}

HMENU tray_menu(const termole_notification *message)
{
    HMENU menu=CreatePopupMenu();
    if (!menu) return NULL;
    for (unsigned i=0;i<message->button_count;++i) {
        wchar_t text[256],escaped[512];
        wide(text,ARRAYSIZE(text),message->labels+message->label_offsets[i]);
        size_t n=0;
        for (const wchar_t *p=text;*p;++p) {
            if (*p==L'&') escaped[n++]=L'&';
            escaped[n++]=*p;
        }
        escaped[n]=0;
        if (!n || !AppendMenuW(menu,MF_STRING,i+1,escaped)) {
            DestroyMenu(menu);
            return NULL;
        }
    }
    return menu;
}

void tray_event(tray_state *tray,script_host *host,WPARAM id,LPARAM event)
{
    if (tray->helper.active || !tray->shown || id!=tray->id || !IsWindow(tray->window)) return;
    switch (event) {
    case NIN_BALLOONHIDE: case NIN_BALLOONTIMEOUT:
        tray_clear(tray,true);
        return;
    case WM_CONTEXTMENU: case WM_RBUTTONUP: {
        POINT pt;
        if (!tray->message.button_count || !GetCursorPos(&pt)) return;
        HMENU menu=tray_menu(&tray->message);
        if (!menu) return;
        int choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,
                                  pt.x,pt.y,0,tray->window,NULL);
        DestroyMenu(menu);
        if (tray->deadline && GetTickCount64()>=tray->deadline) tray_clear(tray,true);
        if (!tray->shown || tray->id!=id || choice<1 || choice>tray->message.button_count ||
            !IsWindow(tray->window)) return;
        tray->message.button=(uint8_t)choice;
        break;
    }
    case NIN_BALLOONUSERCLICK: case WM_LBUTTONUP: case NIN_SELECT: case NIN_KEYSELECT:
        break;
    default: return;
    }
    activate(tray,host);
}

static void activate(tray_state *tray,script_host *host)
{
    dismiss(tray,true,true,true);
    if (tray->message.focus) {
        if (IsIconic(tray->window)) ShowWindow(tray->window,SW_RESTORE);
        SetForegroundWindow(tray->window);
    }
    if (tray->scripted && host) {
        uint16_t cols=0,rows=0;
        termole_session_get_size(tray->session,&cols,&rows);
        script_notification_click(host,&tray->message,cols,rows);
    }
}
