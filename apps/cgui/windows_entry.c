#include "tui_ipc.h"
#include "common/diagnostic.h"
#include "main.h"

int wmain(int argc,wchar_t **argv)
{
    int worker_status;
    if (tui_entry(argc,argv,&worker_status)) return worker_status;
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
