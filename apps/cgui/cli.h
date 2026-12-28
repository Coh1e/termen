#pragma once
#include <stdbool.h>
#include "config.h"
#include "common/diagnostic.h"
#include "ipc/share.h"
#include <termole/tui.h>
#include "termole_licenses.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <wchar.h>
#include <errno.h>
#include "legacy_window.h"
#include <windows.h>
typedef wchar_t cli_char;
#define CLI_PREFIX(arg, literal) (wcsncmp(arg,L##literal,sizeof(literal)-1)==0)
#define CLI_EQ(arg, literal) (wcscmp(arg, L##literal) == 0)
#else
typedef char cli_char;
#define CLI_PREFIX(arg, literal) (strncmp(arg,literal,sizeof(literal)-1)==0)
#define CLI_EQ(arg, literal) (strcmp(arg, literal) == 0)
#endif

typedef struct {
    startup_config config;
#ifdef _WIN32
    legacy_window legacy;
    legacy_profile profile;
#endif
    script_host *host;
    const cli_char *path, *script, *directory, *grid;
    bool grid_pixels;
    initial_window_mode mode_override;
    tui_options tui;
    bool borderless, share, keep_failed, hold;
    // A forwarded process may return any 32-bit status, including -1.
    bool launch_window;
    bool pipe_io;
    bool pipe_error;
    const cli_char *const *environment;
    int environment_count;
    cli_char term_override[sizeof(((startup_config *)0)->child_env)];
    const cli_char **owned_environment;
    int first;
} cli_options;

/* Config and startup-script entries precede --env, so the last override wins.
   Never change the process environment shared with other windows. */
static bool prepare_child_environment(cli_options *options)
{
    const startup_config *cfg = &options->config;
    if (!cfg->child_env_count || options->tui.path) return true;
    size_t count = cfg->child_env_count + options->environment_count;
    const cli_char **entries = malloc(count * sizeof *entries + cfg->child_env_used * sizeof(cli_char));
    if (!entries) return false;
    cli_char *block = (cli_char *)(entries + count);
#ifdef _WIN32
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, cfg->child_env, (int)cfg->child_env_used,
                             block, (int)cfg->child_env_used)) {
        free(entries);
        return false;
    }
#else
    memcpy(block, cfg->child_env, cfg->child_env_used);
#endif
    for (size_t i = 0; i < cfg->child_env_count; ++i) {
        entries[i] = block;
        while (*block) ++block;
        ++block;
    }
    for (int i = 0; i < options->environment_count; ++i)
        entries[cfg->child_env_count + i] = options->environment[i];
    options->owned_environment = entries;
    options->environment = entries;
    options->environment_count = (int)count;
    return true;
}

#ifndef __APPLE__
static int hosted_window(int argc,cli_char **argv,const hosted_io *io);
void tui_set_host(const hosted_io *io);
#endif
static _Thread_local const hosted_io *hosted_mode;

static int parse_cli(int argc, cli_char **argv, cli_options *options)
{
    app_log_threshold(APP_WARNING);
    const bool automatic_color=!hosted_mode && app_log_auto_color();
    app_log_color(automatic_color);
#ifdef _WIN32
    if (argc>1 && CLI_EQ(argv[1],"--c-gui")) {
        if (!parse_legacy_window(argc,argv,&options->legacy,&options->config,&options->first)) {
            fputs("termole: invalid --c-gui window options or configuration\n",stderr);
            return 2;
        }
        options->borderless=options->legacy.borderless;
        if (!hosted_mode && !share_prepare(false,false)) return 1;
        options->launch_window=true;
        return 0;
    }
#endif
    bool serve=false, no_syslog=false;
    const cli_char *pid_target=NULL;
    int next=1;
    for (;next<argc;next++) {
        const cli_char *arg=argv[next];
        if (CLI_EQ(arg,"--server") || CLI_EQ(arg,"-s")) {
            if (serve) return 2;
            serve=true;
        } else if (CLI_EQ(arg,"-S") || CLI_EQ(arg,"--log-no-syslog")) {
            no_syslog=true;
        } else if (CLI_EQ(arg,"-p") || CLI_EQ(arg,"--print-pid") || CLI_PREFIX(arg,"--print-pid=")) {
            if (pid_target) return 2;
            if (CLI_PREFIX(arg,"--print-pid=")) pid_target=arg+sizeof("--print-pid=")-1;
            else if (++next<argc) pid_target=argv[next];
            if (!pid_target || !*pid_target) return 2;
        } else break;
    }
    if (serve || pid_target || no_syslog) {
        if (!serve || next!=argc) {
            fputs("Usage: termole --server [--print-pid FILE|1|2]\n",stderr);
            return 2;
        }
#ifdef __APPLE__
        return server_run(pid_target,NULL);
#else
        return server_run(pid_target,hosted_window);
#endif
    }
    // Forward leading log options in their original order to the hosted window.
    for (int pos=1; !hosted_mode && pos<argc; ++pos) {
        const cli_char *arg=argv[pos];
        if (CLI_EQ(arg,"--client")) {
            if (pos+1>=argc) return server_client(0,argv+argc);
            cli_char *client=argv[pos], *pid=argv[pos+1];
            memmove(argv+3,argv+1,(size_t)(pos-1)*sizeof(*argv));
            argv[1]=client;
            argv[2]=pid;
            return server_client(argc-2,argv+2);
        }
        if (CLI_EQ(arg,"-d") || CLI_EQ(arg,"--log-level")) ++pos;
        else if (!CLI_PREFIX(arg,"-d") && !CLI_PREFIX(arg,"--log-level=") &&
                 !CLI_PREFIX(arg,"-l") && !CLI_EQ(arg,"--log-colorize") &&
                 !CLI_PREFIX(arg,"--log-colorize=")) break;
    }
    if (argc > 1 && CLI_EQ(argv[1], "reload")) return reload_cli(argc-2,argv+2);
    if (argc > 1 && CLI_EQ(argv[1], "cli")) return share_cli(argc - 2, argv + 2);
    const char *usage = "Usage: termole [--share] [-T TITLE] [-t TERM] [-W COLSxROWS | -w WIDTHxHEIGHT] [-m | -F] [-D DIR] [--env NAME=VALUE] [-c FILE] [--script FILE] [-H | --pipe [--stderr]] [[-e | --] PROGRAM [ARG ...]]\n";
    const cli_char *path = NULL, *script = NULL, *title = NULL, *app_id = NULL, *grid = NULL, *directory = NULL;
    bool check_config = false, legacy_cwd = false, gui = false, close_on_exit = false, login_shell = false;
#ifdef _WIN32
    const wchar_t *profile=NULL;
    unsigned cols=0,rows=0;
    bool no_config=false, long_config=false;
#endif
    size_t override_count=0;
    const cli_char *term_value=NULL;
    int i = 1;
    for (; i < argc; ++i) {
        if (CLI_EQ(argv[i], "-m") || CLI_EQ(argv[i], "--maximized")) {
            options->mode_override=START_MAXIMIZED;
            continue;
        }
        if (CLI_EQ(argv[i], "-F") || CLI_EQ(argv[i], "--fullscreen")) {
            options->mode_override=START_FULLSCREEN;
            continue;
        }
#ifdef _WIN32
        if (CLI_EQ(argv[i],"--no-config")) { no_config=true; continue; }
        if (CLI_EQ(argv[i],"--profile")) {
            if (profile || ++i==argc || !*argv[i]) goto invalid;
            profile=argv[i];
            continue;
        }
        if (CLI_EQ(argv[i],"--icon") || CLI_PREFIX(argv[i],"--icon=")) {
            const wchar_t *value=argv[i]+6;
            if (*value) ++value;
            else if (++i<argc) value=argv[i];
            if (!*value || options->legacy.icon) goto invalid;
            options->legacy.icon=value;
            continue;
        }
        if (CLI_EQ(argv[i],"--x") || CLI_PREFIX(argv[i],"--x=") ||
            CLI_EQ(argv[i],"--y") || CLI_PREFIX(argv[i],"--y=")) {
            bool x=argv[i][2]==L'x';
            const wchar_t *value=argv[i]+3;
            if (*value) ++value;
            else if (++i<argc) value=argv[i];
            if ((x ? options->legacy.has_x : options->legacy.has_y) || !*value) goto invalid;
            wchar_t *end=NULL;
            errno=0;
            long pos=wcstol(value,&end,10);
            if (errno==ERANGE || end==value || *end) goto invalid;
            if (x) { options->legacy.has_x=true; options->legacy.x=(int)pos; }
            else { options->legacy.has_y=true; options->legacy.y=(int)pos; }
            continue;
        }
        if (CLI_EQ(argv[i],"--center")) { options->legacy.center=true; continue; }
        if (CLI_EQ(argv[i],"--columns") || CLI_EQ(argv[i],"--rows") || CLI_EQ(argv[i],"--opacity")) {
            bool opacity=CLI_EQ(argv[i],"--opacity");
            unsigned *dest=opacity ? &options->legacy.opacity : CLI_EQ(argv[i],"--columns") ? &cols : &rows;
            if (*dest || ++i==argc || !*argv[i] || argv[i][wcsspn(argv[i],L"0123456789")]) goto invalid;
            unsigned long n=wcstoul(argv[i],NULL,10);
            if (opacity ? (n<10 || n>100) : (!n || n>1000)) goto invalid;
            *dest=(unsigned)n;
            continue;
        }
#endif
        if (CLI_EQ(argv[i], "--gui")) { gui = true; continue; }
        if (CLI_EQ(argv[i],"-t") || CLI_EQ(argv[i],"--term") || CLI_PREFIX(argv[i],"--term=")) {
            if (CLI_PREFIX(argv[i],"--term=")) term_value=argv[i]+sizeof("--term=")-1;
            else {
                if (++i==argc) goto invalid;
                term_value=argv[i];
            }
            if (!*term_value) goto invalid;
            continue;
        }
        if (CLI_EQ(argv[i], "-L") || CLI_EQ(argv[i], "--login-shell")) { login_shell=true; continue; }
        if (CLI_EQ(argv[i], "--close-on-exit")) { close_on_exit = true; continue; }
        if (CLI_PREFIX(argv[i],"-l") || CLI_EQ(argv[i],"--log-colorize") || CLI_PREFIX(argv[i],"--log-colorize=")) {
            if (CLI_EQ(argv[i],"-l") || CLI_EQ(argv[i],"--log-colorize")) app_log_color(automatic_color);
            else {
                const cli_char *mode=argv[i]+(CLI_PREFIX(argv[i],"-l") ? 2 : sizeof("--log-colorize=")-1);
                if (CLI_EQ(mode,"auto")) app_log_color(automatic_color);
                else if (CLI_EQ(mode,"always")) app_log_color(true);
                else if (CLI_EQ(mode,"never")) app_log_color(false);
                else goto invalid;
            }
            continue;
        }
        if (CLI_PREFIX(argv[i],"-d") || CLI_EQ(argv[i],"--log-level") || CLI_PREFIX(argv[i],"--log-level=")) {
            const cli_char *level;
            if (CLI_EQ(argv[i],"-d") || CLI_EQ(argv[i],"--log-level")) {
                if (++i==argc) goto invalid;
                level=argv[i];
            } else level=argv[i]+(CLI_PREFIX(argv[i],"-d") ? 2 : sizeof("--log-level=")-1);
            if (CLI_EQ(level,"none")) app_log_threshold(APP_SILENT);
            else if (CLI_EQ(level,"error")) app_log_threshold(APP_ERROR);
            else if (CLI_EQ(level,"warning")) app_log_threshold(APP_WARNING);
            else if (CLI_EQ(level,"info")) app_log_threshold(APP_INFO);
            else goto invalid;
            continue;
        }
        if (CLI_EQ(argv[i],"-o") || CLI_EQ(argv[i],"--override") || CLI_PREFIX(argv[i],"--override=")) {
            const cli_char *item;
            if (CLI_PREFIX(argv[i],"--override=")) item=argv[i]+sizeof("--override=")-1;
            else {
                if (++i==argc) goto invalid;
                item=argv[i];
            }
            if (!*item) goto invalid;
            argv[1+options->environment_count+override_count++]=(cli_char *)item;
            continue;
        }
        if (CLI_EQ(argv[i], "--env")) {
            if (++i == argc) goto invalid_env;
#ifdef _WIN32
            const cli_char *sep = wcschr(argv[i], L'=');
#else
            const cli_char *sep = strchr(argv[i], '=');
#endif
            if (!sep || sep == argv[i]) goto invalid_env;
            /* Pack env followed by overrides into consumed argv slots. */
            memmove(argv+2+options->environment_count,argv+1+options->environment_count,
                    override_count*sizeof *argv);
            argv[++options->environment_count] = argv[i];
            options->environment = (const cli_char *const *)(argv + 1);
            continue;
        }
        if (CLI_EQ(argv[i], "--version")) {
            return puts("Termole " TERMOLE_VERSION) < 0 ? 1 : 0;
        }
        if (CLI_EQ(argv[i], "--licenses")) {
            return fputs((const char *)termole_licenses, stdout) < 0 ? 1 : 0;
        }
        if (CLI_EQ(argv[i], "--help")) {
            fputs(usage, stdout);
            puts("       termole [--pipe [--stderr]] [--borderless] --js FILE [-- ARG ...]");
            puts("       termole --server [--print-pid FILE|1|2]");
#ifndef __APPLE__
            puts("       termole --client PID [-N|--no-wait] [-H|--pipe [--stderr]] [-E|--client-environment] [-D DIR] [--env NAME=VALUE] -- PROGRAM [ARGS...]");
            puts("       termole --client PID [--pipe [--stderr]] --js FILE [-- ARGS...]");
#endif
            puts("       termole cli list --server PID | cli info (--server PID --id ID | --current)");
            puts("       termole -C | --check-config [-c FILE] [--script FILE]");
            puts("       -a, --app-id, --class ID      set window application identity");
            puts("       -D, --working-directory DIR   start the child process in DIR");
            puts("       -d, --log-level info|warning|error|none    -l, --log-colorize[=never|always|auto]");
            puts("       -L, --login-shell            prefix argv[0] with '-' for terminal children");
            puts("       -o, --override [TABLE.]KEY=VALUE   override a setting after scripts (repeatable)");
            puts("       --env NAME=VALUE              override a child variable (repeatable)");
            puts("       -H, --hold                   keep terminal open after the child exits");
            puts("       --gui [--icon FILE] [--center | --x X --y Y]");
            puts("       --gui                        retain failed child output unless --close-on-exit");
            puts("       termole --version | --licenses");
            return 0;
        }
        if (CLI_EQ(argv[i], "-C") || CLI_EQ(argv[i], "--check-config")) {
            if (check_config) goto invalid;
            check_config = true;
        } else if (CLI_EQ(argv[i], "-c") || CLI_EQ(argv[i], "--config")) {
            if (++i >= argc || !argv[i][0]) goto invalid;
            path = argv[i];
#ifdef _WIN32
            long_config=CLI_EQ(argv[i-1],"--config");
        } else if (!wcsncmp(argv[i], L"--config=", 9)) {
#else
        } else if (!strncmp(argv[i], "--config=", 9)) {
#endif
            path = argv[i] + 9;
#ifdef _WIN32
            long_config=true;
#endif
            if (!*path) goto invalid;
        } else if (CLI_EQ(argv[i], "-D") || CLI_EQ(argv[i], "--working-directory") || CLI_EQ(argv[i], "--cwd")) {
            legacy_cwd = CLI_EQ(argv[i], "--cwd");
            if (directory || ++i>=argc || !argv[i][0]) goto invalid;
            directory=argv[i];
#ifdef _WIN32
        } else if (!wcsncmp(argv[i],L"--working-directory=",20)) {
#else
        } else if (!strncmp(argv[i],"--working-directory=",20)) {
#endif
            if (directory || !argv[i][20]) goto invalid;
            directory=argv[i]+20;
        } else if (CLI_EQ(argv[i], "--script")) {
            if (++i >= argc || !argv[i][0]) goto invalid;
            script = argv[i];
        } else if (CLI_EQ(argv[i], "-a") || CLI_EQ(argv[i], "--class") || CLI_EQ(argv[i], "--app-id")) {
            if (++i == argc) goto invalid;
            app_id = argv[i];
        } else if (CLI_PREFIX(argv[i],"--app-id=")) {
            app_id=argv[i]+9;
        } else if (CLI_PREFIX(argv[i],"--class=")) {
            app_id=argv[i]+8;
        } else if (CLI_EQ(argv[i], "-T") || CLI_EQ(argv[i], "--title")) {
            if (++i == argc) goto invalid;
            title = argv[i];
        } else if (CLI_EQ(argv[i], "-W") || CLI_EQ(argv[i], "-w") ||
                   CLI_EQ(argv[i],"--window-size-chars") || CLI_EQ(argv[i],"--window-size-pixels")) {
            options->grid_pixels = CLI_EQ(argv[i], "-w") || CLI_EQ(argv[i],"--window-size-pixels");
            if (grid || ++i == argc) goto invalid;
            grid = argv[i];
        } else if (CLI_PREFIX(argv[i],"--window-size-chars=") || CLI_PREFIX(argv[i],"--window-size-pixels=")) {
            if (grid) goto invalid;
            options->grid_pixels=CLI_PREFIX(argv[i],"--window-size-pixels=");
            grid=argv[i]+(options->grid_pixels ? sizeof("--window-size-pixels=")-1 : sizeof("--window-size-chars=")-1);
        } else if (CLI_EQ(argv[i], "--js")) {
            if (++i >= argc || !argv[i][0]) goto invalid;
            options->tui.path = argv[i++];
            if (i < argc) {
                if (!CLI_EQ(argv[i], "--")) goto invalid;
                ++i;
            }
            options->tui.args = (const tui_char *const *)(argv + i);
            options->tui.count = argc - i;
            options->tui.pipe_io = options->pipe_io;
            options->tui.pipe_error = options->pipe_error;
            break;
        } else if (CLI_EQ(argv[i], "--borderless")) options->borderless = true;
        else if (CLI_EQ(argv[i], "--share")) options->share = true;
        else if (CLI_EQ(argv[i], "-H") || CLI_EQ(argv[i], "--hold")) options->hold = true;
        else if (CLI_EQ(argv[i], "--pipe")) {
            if (options->pipe_io) goto invalid;
            options->pipe_io = true;
        } else if (CLI_EQ(argv[i], "--stderr")) {
            if (options->pipe_error) goto invalid;
            options->pipe_error = true;
        }
        else if (CLI_EQ(argv[i], "--") || CLI_EQ(argv[i], "-e")) {
            if (++i == argc) goto invalid;
            break;
        } else if (argv[i][0] == '-') {
            fputs("termole: unknown option\n", stderr);
            goto invalid;
        }
        else break;
    }
    if (options->hold && (options->pipe_io || options->tui.path || check_config || close_on_exit)) goto invalid;
    if ((options->pipe_error && !options->pipe_io) || (options->pipe_io && !options->tui.path && i == argc) ||
        (!options->tui.path && i < argc && !argv[i][0])) goto invalid;
    if (options->environment_count && (options->tui.path || check_config)) goto invalid;
    options->keep_failed = gui && !close_on_exit && !options->pipe_io && !options->tui.path;
    options->first = i;
    options->path = path;
    options->script = script;
    options->directory = directory;
    options->grid = grid;
    if (check_config && (i != argc || options->pipe_io || options->tui.path || options->share)) goto invalid;
    /* Dedicated flags follow generic overrides and survive configuration reloads. */
    if (term_value) {
        cli_char *item=options->term_override;
        size_t n=0;
        for (; n<5; ++n) item[n]="term="[n];
        while (*term_value) {
            if (n+1>=sizeof options->term_override/sizeof *item) goto invalid;
            item[n++]=*term_value++;
        }
        item[n]=0;
        argv[1+options->environment_count+override_count++]=item;
    }
#ifdef _WIN32
    /* v0.1.1 standalone callers pass grid dimensions without --gui.
       This selects the window configuration, not failed-child retention. */
    if ((cols || rows) && !options->pipe_io) gui=true;
    bool positioned=options->legacy.has_x || options->legacy.has_y;
    if (positioned && options->legacy.center) goto invalid;
    if ((profile || cols || rows || no_config || positioned || options->legacy.icon || options->legacy.center || options->legacy.opacity) && (!gui || check_config || options->tui.path)) goto invalid;
    if (profile && (!path || no_config)) goto invalid;
    if (no_config) {
        if (!config_read_text("",&options->config)) return 2;
        options->profile.active=true;
        options->path=NULL;
    } else if (gui && path && (long_config || profile) && !check_config && !options->tui.path &&
               !load_legacy_profile(path,profile,&options->profile,&options->config)) return 2;
    if (options->profile.active) {
        /* ABI 3 profile coordinates start at the client origin. */
        grid_layout *layout=&options->config.layout;
        layout->left=layout->right=layout->top=layout->bottom=0;
        if (script || override_count || directory) goto invalid;
        legacy_window *window=&options->profile.window;
        if (options->legacy.opacity) window->opacity=options->legacy.opacity;
        window->center|=options->legacy.center;
        if (positioned && window->center) goto invalid;
        window->icon=options->legacy.icon;
        window->has_x=options->legacy.has_x;
        window->has_y=options->legacy.has_y;
        window->x=options->legacy.x;
        window->y=options->legacy.y;
        options->borderless|=window->borderless;
        options->legacy=*window;
    } else
#endif
    if (!config_prepare_options(path,script,directory,NULL,&options->config,NULL,
                                check_config ? NULL : &options->host,
                                (const cli_char *const *)(argv+1+options->environment_count),override_count)) return check_config ? 230 : legacy_cwd ? 1 : 2;
#ifdef _WIN32
    if (cols || rows) {
        if (grid) goto invalid;
        if (cols) options->config.columns=(uint16_t)cols;
        if (rows) options->config.rows=(uint16_t)rows;
        options->config.has_size=true;
    }
#endif
    if (login_shell) options->config.login_shell=true;
    if (options->mode_override) options->config.initial_mode=options->mode_override;
    if (grid) {
        char text[32];
        size_t n = 0;
        while (grid[n]) {
            if (n == sizeof(text)-1 || (unsigned)grid[n] > 127) goto invalid;
            text[n] = (char)grid[n];
            ++n;
        }
        text[n] = 0;
        if (!config_assign(&options->config, "main", options->grid_pixels ? "initial-window-size-pixels" : "initial-window-size-chars", text)) goto invalid;
    }
    if (app_id) {
#ifdef _WIN32
        char id[sizeof options->config.app_id];
        if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, app_id, -1, id, sizeof id, NULL, NULL)) goto invalid;
#else
        const char *id=app_id;
#endif
        if (!config_assign(&options->config,"main","app-id",id)) goto invalid;
    }
    if (title) {
#ifdef _WIN32
        if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, title, -1, options->config.title,
                                 sizeof(options->config.title), NULL, NULL)) goto invalid;
        options->config.has_title = true;
#else
        if (!config_assign(&options->config, "main", "title", title)) goto invalid;
#endif
    }
    if (check_config) {
        app_log(APP_INFO,"termole: configuration valid\n");
        return 0;
    }
    if (!prepare_child_environment(options) || (!hosted_mode && !share_prepare(options->share, options->pipe_io))) {
        free(options->owned_environment);
        script_close(options->host);
        return 1;
    }
    options->launch_window=true;
    return 0;
invalid_env:
    fputs("termole: invalid --env, expected NAME=VALUE\n", stderr);
invalid:
    script_close(options->host);
    fputs(usage, stderr);
    return 2;
}
#undef CLI_EQ
