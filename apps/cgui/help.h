#pragma once
#include "cli/usage.h"
#include "termen_help.h"

static int show_help(const char *syntax,const char *summary,const char *options)
{
    printf("Usage: termen %s\n%s\n%s",syntax,summary,options);
    puts("\nReport bugs to <https://github.com/Coh1e/termen/issues>.\n"
         "Home page: <https://github.com/Coh1e/termen>.");
#ifndef _WIN32
    puts("For the complete manual, see termen(1).");
#endif
    return ferror(stdout) ? 1 : 0;
}

static int main_help(void)
{
    return show_help("[OPTION]... [[-- | -e] PROGRAM [ARG]...]\n"
                     "       termen [OPTION]... --lua FILE [-- ARG...]\n"
                     "       termen --check-config [OPTION]...\n"
                     "       termen --server [OPTION]...\n"
#ifndef __APPLE__
                     "       termen --client PID [OPTION]... -- PROGRAM [ARG...]\n"
                     "       termen --client PID [OPTION]... --lua FILE [-- ARG...]\n"
#endif
                     "       termen cli COMMAND [OPTION]...\n"
                     "       termen reload PID",
                     "Run PROGRAM in a terminal window. With no PROGRAM, start a shell.\n"
                     "Options stop at PROGRAM. Use -- to pass a command such as 'cli' literally.\n"
                     "Required arguments for long options are required for short options too.\n\n"
                     "Exit status:\n"
                     "  A completed program returns its own status. Termen returns 1 for an\n"
                     "  operational failure, 2 for invalid usage or startup settings, and 230\n"
                     "  for a failed configuration check.\n\n"
                     "Examples:\n"
#ifdef _WIN32
                     "  termen --pipe -- cmd.exe /d /c echo --help\n"
#else
                     "  termen --hold -- ls -la\n"
#endif
                     "  termen -C -d info -o locked-title=true\n\n"
                     "Append --help to a mode or command, e.g. termen --gui --help.\n"
                     "See 'termen cli --help' for session queries and\n"
                     "'termen reload --help' for reloading running windows.",help_main);
}

static int client_help(void)
{
#ifdef __APPLE__
    return usage_error("","--client is unavailable on this platform",NULL);
#else
    return show_help("--client PID [OPTION]... -- PROGRAM [ARG...]\n"
                     "       termen --client PID [OPTION]... --lua FILE [-- ARG...]",
                     "Open a window on a running Termen server. Use the PID printed by\n"
                     "'termen --server --print-pid 1'. By default, wait for the child\n"
                     "and return its status. Use -N to return once PROGRAM starts.\n"
                     "Do not combine -N with --pipe or --lua. Use -E only with a trusted server.\n"
                     "Resolve relative paths from the client directory. See termen --lua --help.\n"
                     "A final --lua --help shows script help locally, without contacting PID.",help_client);
#endif
}

static int mode_help(cli_mode mode)
{
    switch (mode) {
    case MODE_CLIENT: return client_help();
    case MODE_SERVER:
        return show_help("--server [OPTION]...",
                             "Listen in the foreground without opening a window. Use a new PID file\n"
                             "or print the PID once the server is ready. For example:\n\n"
                             "  termen --server --print-pid 1\n"
#ifndef __APPLE__
                             "  termen --client PID -- PROGRAM    (in another terminal)\n\n"
                             "Replace PID with the printed number. Hosted windows remain private.",
#else
                             "This platform does not host client windows.",
#endif
                             help_server);
    case MODE_RELOAD:
        return show_help("reload PID","Reload the configuration of a window or server owned by this user.\n"
                         "Use the Termen process ID. Sharing is not required. If validation\n"
                         "fails, participating windows keep their previous settings.",help_reload);
    case MODE_CHECK:
        return show_help("--check-config [OPTION]...",
                "Check Lua settings without opening a window.\n"
                "Success is silent by default. A failed configuration check returns 230.\n\n"
                "Apply -o in order, then dedicated settings. The last -t wins.\n"
                "Title, identity and size are checked without creating a window.\n"
                "Omit PROGRAM, --pipe, --lua, --env, --hold and --share.\n\n"
                "Example: termen -C -d info -o locked-title=true",help_check);
    case MODE_GUI:
        return show_help("--gui [OPTION]... [-- PROGRAM [ARG...]]",
                "Keep failed child output visible until the window closes.\n"
#ifdef _WIN32
                "Use -c or --config for settings.\n"
#endif
                "For program and configuration options, see 'termen --help'.",help_gui);
    case MODE_LUA:
        return show_help("[OPTION]... --lua FILE [-- ARG...]\n"
                         "       termen [OPTION]... --app NAME [-- ARG...]",
                                 "Use --lua for a LuaJIT source file or --app for an installed application.\n"
                                 "Pass arguments after --. Use -c for Lua settings.\n"
                                 "Omit --env and --hold. Use ./--help to run a file named --help.\n"
                                 "For configuration options, see 'termen --help'.",help_lua);
    case MODE_CLI:
        return show_help("cli COMMAND [OPTION]...",
                         "Inspect a window started with --share. Use its Termen process ID,\n"
                         "not the PID of the shell inside it. Try 'termen cli list --help'.\n\n"
                         "Commands:\n  list   list sessions\n  info   inspect one session",help_cli);
    case MODE_LIST:
        return show_help("cli list --server PID","List sessions as JSON. A shared window returns its ID and pipe flag.\n"
                                 "A server returns [] because hosted windows are private.\n"
                                 "Use the ID with 'termen cli info --server PID --id ID'.",help_list);
    case MODE_INFO:
        return show_help("cli info (--server PID --id ID | --current)",
                                 "Print one shared session as JSON. Use --current inside the window\n"
                                 "or pass both its host PID and the ID returned by cli list.",help_info);
    default: return main_help();
    }
}
