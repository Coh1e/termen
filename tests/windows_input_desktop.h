#pragma once
#include <windows.h>
#include <stdio.h>

// A private desktop isolates real keyboard and mouse input, not the clipboard.
// Keep it for the lifetime of the test process and never switch the user to it.
static wchar_t desktop_name[80];
static int isolate_test_desktop(void)
{
    DWORD count=GetEnvironmentVariableW(L"TERMOLE_TEST_DESKTOP",desktop_name,ARRAYSIZE(desktop_name));
    if (count) {
        unsigned long owner=0;
        unsigned long long stamp=0;
        wchar_t extra;
        if (count>=ARRAYSIZE(desktop_name) ||
            swscanf(desktop_name,L"TermenInput-%lu-%llu%lc",&owner,&stamp,&extra)!=2) return 0;
        wchar_t actual[ARRAYSIZE(desktop_name)];
        DWORD bytes;
        if (!GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()),UOI_NAME,
                actual,sizeof actual,&bytes) || wcscmp(actual,desktop_name)) return 0;
        DWORD pid=0;
        HWND anchor=FindWindowW(L"STATIC",desktop_name);
        if (!anchor || !GetWindowThreadProcessId(anchor,&pid) || pid!=owner) return 0;
        return 1;
    }
    swprintf(desktop_name,ARRAYSIZE(desktop_name),L"TermenInput-%lu-%llu",
             GetCurrentProcessId(),(unsigned long long)GetTickCount64());
    HDESK desktop=CreateDesktopW(desktop_name,NULL,NULL,0,GENERIC_ALL,NULL);
    if (desktop && SetThreadDesktop(desktop)) return 1;
    fprintf(stderr,"cannot create input test desktop: %lu\n",GetLastError());
    return 0;
}
