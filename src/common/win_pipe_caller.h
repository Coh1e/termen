#pragma once
#include <windows.h>
#include <tlhelp32.h>

/* EOF only closes stdin. Track the launching process independently so that
   abandoned sessions can close even when stdout is blocked. */
static inline HANDLE win_pipe_caller(void)
{
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return NULL;
    PROCESSENTRY32W entry = {0};
    entry.dwSize = sizeof entry;
    DWORD parent = 0;
    for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry)) {
        if (entry.th32ProcessID == GetCurrentProcessId()) {
            parent = entry.th32ParentProcessID;
            break;
        }
    }
    CloseHandle(snapshot);
    if (!parent) return NULL;
    HANDLE caller = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, parent);
    if (!caller) return NULL;
    FILETIME launched, created, end, kernel, user;
    if (!GetProcessTimes(GetCurrentProcess(), &launched, &end, &kernel, &user) ||
        !GetProcessTimes(caller, &created, &end, &kernel, &user) ||
        CompareFileTime(&created, &launched) > 0) {
        CloseHandle(caller);
        return NULL;
    }
    return caller;
}
