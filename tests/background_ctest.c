/* Run CTest on a non-interactive desktop. Never switch the input desktop.
   Desktops share a clipboard, so tests still need private clipboard providers.
   Build with gcc -municode tests/background_ctest.c -o background_ctest.exe */
#include <windows.h>
#include <stdio.h>
#include <wchar.h>

int wmain(int argc,wchar_t **argv)
{
    if (argc<2 || wcscmp(argv[1],L"ctest")) return 2;
    wchar_t path[32768],name[96];
    DWORD n=SearchPathW(NULL,L"ctest.exe",NULL,ARRAYSIZE(path),path,NULL);
    if (!n || n>=ARRAYSIZE(path)) return 3;
    swprintf(name,ARRAYSIZE(name),L"TermoleTests-%lu-%llu",GetCurrentProcessId(),GetTickCount64());
    HDESK desk=CreateDesktopW(name,NULL,NULL,0,GENERIC_ALL,NULL);
    if (!desk || !SetThreadDesktop(desk)) goto error;
    HANDLE job=CreateJobObjectW(NULL,NULL);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits={0};
    limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!job || !SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limits,sizeof limits)) goto error;
    wchar_t *cmd=GetCommandLineW();
    int quoted=0;
    while (*cmd && (quoted || (*cmd!=' ' && *cmd!='\t'))) {
        if (*cmd=='"') quoted=!quoted;
        cmd++;
    }
    cmd+=wcsspn(cmd,L" \t");
    wchar_t station[256],qualified[360];
    DWORD bytes;
    if (!GetUserObjectInformationW(GetProcessWindowStation(),UOI_NAME,station,sizeof station,&bytes)) goto error;
    if (swprintf(qualified,ARRAYSIZE(qualified),L"%ls\\%ls",station,name)<0) goto error;
    STARTUPINFOW si={.cb=sizeof si,.lpDesktop=qualified};
    PROCESS_INFORMATION pi={0};
    if (!CreateProcessW(path,cmd,NULL,NULL,FALSE,CREATE_NO_WINDOW|CREATE_SUSPENDED,
                        NULL,NULL,&si,&pi)) goto error;
    if (!AssignProcessToJobObject(job,pi.hProcess) || ResumeThread(pi.hThread)==(DWORD)-1) {
        TerminateProcess(pi.hProcess,1);
        goto error;
    }
    fwprintf(stderr,L"CTest desktop %ls, pid %lu\n",name,pi.dwProcessId);
    DWORD code=1;
    if (WaitForSingleObject(pi.hProcess,INFINITE)!=WAIT_OBJECT_0 ||
        !GetExitCodeProcess(pi.hProcess,&code)) goto error;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(job);
    return (int)code;
error:
    fprintf(stderr,"Background CTest failed (%lu)\n",GetLastError());
    return 1;
}
