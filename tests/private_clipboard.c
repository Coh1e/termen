#define _WIN32_WINNT 0x0A00
#include "gui/cview_layout.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Run in a dedicated process. No clipboard call is allowed on the original
   window station, even if private desktop setup fails. */
static HWINSTA station;
static HDESK desktop;
static termole_vt *vt;
static int revoke,rendered;

static int isolated(void)
{
    return GetProcessWindowStation()==station &&
           GetThreadDesktop(GetCurrentThreadId())==desktop;
}

static LRESULT CALLBACK owner(HWND hwnd,UINT msg,WPARAM w,LPARAM l)
{
    if (msg!=WM_RENDERFORMAT || w!=CF_UNICODETEXT)
        return DefWindowProcW(hwnd,msg,w,l);
    if (!isolated()) return 0;
    if (revoke) {
        vt_osc52_policy(vt,OSC52_DISABLED);
        vt_osc52_policy(vt,OSC52_ENABLED);
    }
    const wchar_t value[]=L"延迟🦀";
    HGLOBAL block=GlobalAlloc(GMEM_MOVEABLE,sizeof value);
    void *dest=block ? GlobalLock(block) : NULL;
    if (dest) {
        memcpy(dest,value,sizeof value);
        GlobalUnlock(block);
        if (SetClipboardData(CF_UNICODETEXT,block)) {
            ++rendered;
            return 0;
        }
    }
    if (block) GlobalFree(block);
    return 0;
}

static DWORD WINAPI probe(void *unused)
{
    (void)unused;
    if (!SetThreadDesktop(desktop) || !isolated()) return 2;
    WNDCLASSW cls={.lpfnWndProc=owner,.hInstance=GetModuleHandleW(NULL),
                   .lpszClassName=L"TermolePrivateOwner"};
    if (!RegisterClassW(&cls)) return 3;
    HWND hwnd=CreateWindowW(cls.lpszClassName,L"",WS_POPUP,0,0,1,1,NULL,NULL,cls.hInstance,NULL);
    DWORD result=4;
    if (!hwnd || termole_vt_create(10,4,&vt)!=TERMOLE_CORE_OK) goto done;
    vt_osc52_policy(vt,OSC52_ENABLED);
    for (revoke=1;revoke>=0;--revoke) {
        rendered=0;
        const char query[]="\033]52;c;?\a";
        if (termole_vt_feed(vt,query,sizeof query-1)!=TERMOLE_CORE_OK) goto done;
        osc52_batch batch={0};
        vt_osc52_take(vt,&batch);
        uint64_t epoch=batch.epoch;
        int valid=batch.count==1 && batch.items[0].query && batch.items[0].target=='c';
        osc52_release(&batch);
        if (!valid || !isolated() || !OpenClipboard(hwnd)) goto done;
        int empty=EmptyClipboard();
        if (empty) SetClipboardData(CF_UNICODETEXT,NULL);
        if (!CloseClipboard() || !empty || rendered || !isolated()) goto done;
        size_t bytes=0;
        char *text=cview_osc52_read(hwnd,&bytes);
        int current=vt_osc52_epoch(vt)==epoch;
        valid=text && bytes==sizeof("延迟🦀")-1 && !memcmp(text,"延迟🦀",bytes) &&
              rendered==1 && current==!revoke;
        free(text);
        if (!valid) goto done;
    }
    result=0;
done:
    if (hwnd) DestroyWindow(hwnd);
    if (vt) termole_vt_free(vt);
    UnregisterClassW(cls.lpszClassName,cls.hInstance);
    return result;
}

int main(void)
{
    HWINSTA original=GetProcessWindowStation();
    if (!original) return 1;
    wchar_t name[80];
    swprintf(name,80,L"TermoleTest-%lu-%llu",GetCurrentProcessId(),GetTickCount64());
    station=CreateWindowStationW(name,CWF_CREATE_ONLY,WINSTA_CREATEDESKTOP |
        WINSTA_ACCESSCLIPBOARD | WINSTA_READATTRIBUTES | WINSTA_ACCESSGLOBALATOMS,NULL);
    if (!station) {
        DWORD error=GetLastError();
        fprintf(stderr,"CreateWindowStation failed (%lu), no clipboard accessed\n",error);
        return error==ERROR_ACCESS_DENIED ? 77 : 1;
    }
    USEROBJECTFLAGS flags={0};
    DWORD bytes=0,result=1;
    if (station!=original && GetUserObjectInformationW(station,UOI_FLAGS,&flags,sizeof flags,&bytes) &&
        !(flags.dwFlags&WSF_VISIBLE) && SetProcessWindowStation(station)) {
        desktop=CreateDesktopW(L"Test",NULL,NULL,0,GENERIC_ALL,NULL);
        if (desktop && GetProcessWindowStation()==station) {
            HANDLE thread=CreateThread(NULL,0,probe,NULL,0,NULL);
            if (thread) {
                if (WaitForSingleObject(thread,INFINITE)!=WAIT_OBJECT_0) ExitProcess(1);
                if (!GetExitCodeThread(thread,&result)) result=1;
                CloseHandle(thread);
            }
        }
        if (desktop) CloseDesktop(desktop);
        if (!SetProcessWindowStation(original)) result=1;
    }
    CloseWindowStation(station);
    return (int)result;
}
