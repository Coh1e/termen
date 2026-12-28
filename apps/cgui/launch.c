#include "launch.h"
#include "terminal_spawn.h"
#include <stdlib.h>

bool launch_url(bell_state *children,const char *pattern,const char *url)
{
    launch_command cmd;
    if (!launch_expand(&cmd,pattern,"${url}",url)) return false;
    bool ok=launch_prepared(children,&cmd);
    launch_free(&cmd);
    return ok;
}

bool launch_prepared(bell_state *children,const launch_command *cmd)
{
#ifdef _WIN32
    struct bell_child *task=children ? malloc(sizeof *task) : NULL;
    if (children && !task) return false;
    wchar_t *line=malloc(32767*sizeof *line);
    STARTUPINFOW si={.cb=sizeof si};
    PROCESS_INFORMATION pi={0};
    bool ok=line && MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,cmd->line,-1,line,32767) &&
        CreateProcessW(NULL,line,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,NULL,&si,&pi);
    if (ok) {
        CloseHandle(pi.hThread);
        if (task) {
            *task=(struct bell_child){pi.hProcess,children->children};
            children->children=task;
        } else CloseHandle(pi.hProcess);
    } else free(task);
    free(line);
#else
    bool ok=gui_spawn_launcher(children,cmd->argv[0],cmd->argv);
#endif
    return ok;
}
