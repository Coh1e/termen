#include "windows_input_desktop.h"
#include <wchar.h>

// Keep the private desktop's text services alive across serial CTest probes.
// Only probes calling isolate_test_desktop join it. CTest stays on its own desktop.
int main(void)
{
    HDESK original=GetThreadDesktop(GetCurrentThreadId());
    wchar_t original_name[256];
    DWORD size;
    if (!GetUserObjectInformationW(original,UOI_NAME,original_name,sizeof original_name,&size)) return 1;
    SetEnvironmentVariableW(L"TERMOLE_TEST_DESKTOP",NULL);
    if (!isolate_test_desktop()) return 1;
    HWND anchor=CreateWindowW(L"STATIC",desktop_name,WS_POPUP,0,0,1,1,NULL,NULL,NULL,NULL);
    if (!anchor || !SetEnvironmentVariableW(L"TERMOLE_TEST_DESKTOP",desktop_name)) return 1;
    SetFocus(anchor);
    if (GetFocus()!=anchor) return 1;

    // Preserve the original quoting of all CTest options.
    wchar_t *args=GetCommandLineW();
    int quoted=0;
    while (*args && (quoted || (*args!=' ' && *args!='\t'))) {
        if (*args=='"') quoted=!quoted;
        ++args;
    }
    static wchar_t command[32768];
    int n=swprintf(command,ARRAYSIZE(command),L"ctest%ls -j1",args);
    if (n<0 || n>=(int)ARRAYSIZE(command)) return 1;
    STARTUPINFOW si={.cb=sizeof si,.lpDesktop=original_name};
    PROCESS_INFORMATION pi={0};
    DWORD code=1;
    if (CreateProcessW(TERMOLE_CTEST_PATH,command,NULL,NULL,TRUE,0,NULL,NULL,&si,&pi)) {
        CloseHandle(pi.hThread);
        while (MsgWaitForMultipleObjects(1,&pi.hProcess,FALSE,INFINITE,QS_ALLINPUT)==WAIT_OBJECT_0+1) {
            MSG msg;
            while (PeekMessageW(&msg,NULL,0,0,PM_REMOVE)) DispatchMessageW(&msg);
        }
        if (WaitForSingleObject(pi.hProcess,INFINITE)==WAIT_OBJECT_0)
            GetExitCodeProcess(pi.hProcess,&code);
        CloseHandle(pi.hProcess);
    } else fprintf(stderr,"Cannot start CTest: %lu\n",GetLastError());
    ULONGLONG start=GetTickCount64();
    if (!DestroyWindow(anchor)) return 1;
    fprintf(stderr,"Private desktop window closed in %llu ms\n",GetTickCount64()-start);
    return (int)code;
}
