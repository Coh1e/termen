#include "tray.h"
#include <string.h>
#include <stdio.h>
#include <wchar.h>

static void wide(wchar_t *dest,int count,const char *text)
{
    if (!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text,-1,dest,count)) dest[0]=0;
}

static void dismiss(tray_state *tray,bool report,bool clicked)
{
    if (!tray->shown) return;
    tray->shown=false;
    tray->deadline=0;
    termole_session_active_notification(tray->session,NULL);
    NOTIFYICONDATAW icon={.cbSize=sizeof icon,.hWnd=tray->window,.uID=tray->id};
    tray->notify(NIM_DELETE,&icon);
    if (report) {
        char response[320];
        size_t length=termole_notification_response(&tray->message,clicked,tray->message.button,response);
        if (length) termole_session_write(tray->session,response,length);
    }
}

void tray_clear(tray_state *tray,bool report)
{
    dismiss(tray,report,false);
}

static void show(tray_state *tray,const termole_notification *message,bool scripted)
{
    tray_clear(tray,true);
    if (!++tray->id) ++tray->id;
    NOTIFYICONDATAW icon={.cbSize=sizeof icon,.hWnd=tray->window,.uID=tray->id,
        .uFlags=NIF_ICON|NIF_MESSAGE|NIF_INFO|NIF_TIP,.uCallbackMessage=TERMOLE_TRAY_EVENT};
    icon.hIcon=LoadIconW(NULL,IDI_APPLICATION);
    wcscpy(icon.szTip,L"Termole");
    wide(icon.szInfoTitle,ARRAYSIZE(icon.szInfoTitle),*message->body && *message->title ? message->title : "Termole");
    wide(icon.szInfo,ARRAYSIZE(icon.szInfo),*message->body ? message->body : message->title);
    icon.dwInfoFlags=message->urgency==2 ? NIIF_ERROR : NIIF_INFO;
    if (!*message->sound_name || !strcmp(message->sound_name,"silent")) icon.dwInfoFlags|=NIIF_NOSOUND;
    if (!tray->notify(NIM_ADD,&icon)) return;
    tray->message=*message;
    tray->shown=true;
    uint64_t delay=message->timeout_ms<0 ? 30000 : (uint64_t)message->timeout_ms;
    tray->deadline=delay ? GetTickCount64()+delay : 0;
    tray->scripted=scripted;
    termole_session_active_notification(tray->session,message);
}

void tray_update(tray_state *tray,const termole_shell_batch *batch,int selected)
{
    for (unsigned i=0;i<=batch->request_count;++i) {
        if (batch->reset_before[i]) tray_clear(tray,false);
        if (i==batch->request_count) break;
        const termole_notice_request *request=&batch->requests[i];
        if (request->action==TERMOLE_NOTICE_SHOW && request->offset==selected) {
            show(tray,&batch->notifications[selected],selected>=batch->script_start);
            selected=-1;
        } else if (request->action==TERMOLE_NOTICE_ALIVE) {
            const char *id=request->length ? batch->control_ids+request->offset : "0";
            const char *active=!tray->shown ? "" : (*tray->message.id ? tray->message.id : "0");
            char reply[320];
            int n=snprintf(reply,sizeof reply,"\033]99;i=%.*s:p=alive;%s\033\\",
                           request->length ? request->length : 1,id,active);
            if (n>0 && (size_t)n<sizeof reply) termole_session_write(tray->session,reply,(size_t)n);
        } else if (request->action==TERMOLE_NOTICE_CLOSE && tray->shown) {
            const char *id=*tray->message.id ? tray->message.id : "0";
            if (strlen(id)==request->length &&
                !memcmp(id,batch->control_ids+request->offset,request->length)) tray_clear(tray,true);
        }
    }
    if (selected>=0) show(tray,&batch->notifications[selected],selected>=batch->script_start);
    if (tray->deadline && GetTickCount64()>=tray->deadline) tray_clear(tray,true);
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
    if (!tray->shown || id!=tray->id || !IsWindow(tray->window)) return;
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
    dismiss(tray,true,true);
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
