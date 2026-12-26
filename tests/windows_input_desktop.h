#pragma once
#include <windows.h>
#include <stdio.h>

// A private desktop isolates real keyboard and mouse input, not the clipboard.
// Keep it for the lifetime of the test process and never switch the user to it.
static wchar_t desktop_name[80];
static int isolate_test_desktop(void)
{
    swprintf(desktop_name,ARRAYSIZE(desktop_name),L"TermoleInput-%lu-%llu",
             GetCurrentProcessId(),(unsigned long long)GetTickCount64());
    HDESK desktop=CreateDesktopW(desktop_name,NULL,NULL,0,GENERIC_ALL,NULL);
    if (desktop && SetThreadDesktop(desktop)) return 1;
    fprintf(stderr,"cannot create input test desktop: %lu\n",GetLastError());
    return 0;
}
