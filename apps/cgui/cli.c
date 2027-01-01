#include "cli.h"
#include "host.h"
#include "termole_licenses.h"
#include "help.h"

_Thread_local const hosted_io *hosted_mode;

/* Configuration entries precede --env, so the last override wins.
   Never change the process environment shared with other windows. */
static bool prepare_child_environment(cli_options *options)
{
    const startup_config *cfg = &options->window->config;
    if (!cfg->child_env_count || options->window->tui.path) return true;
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

static const char *help_topic(cli_mode mode)
{
    static const char *const topics[]={
        [MODE_WINDOW]="", [MODE_CLIENT]=" --client", [MODE_SERVER]=" --server",
        [MODE_RELOAD]=" reload", [MODE_CLI]=" cli",
        [MODE_LIST]=" cli list", [MODE_INFO]=" cli info", [MODE_LUA]=" --lua",
        [MODE_CHECK]=" --check-config", [MODE_GUI]=" --gui"
    };
    return topics[mode];
}

/* Validate client sizes before IPC with the same grammar as local windows. */
static int apply_grid(const char *topic,startup_config *config,const cli_char *grid,bool pixels)
{
    char text[32];
    size_t n=0;
    while (grid[n] && n<sizeof text-1 && (unsigned)grid[n]<=127) {
        text[n]=(char)grid[n];
        ++n;
    }
    text[n]=0;
    if (!grid[n] && config_assign(config,"main",pixels ? "initial-window-size-pixels" :
                                  "initial-window-size-chars",text)) return 0;
    char reason[96];
    snprintf(reason,sizeof reason,"invalid size for --window-size-%s (expected %s, 1 to %u)",
             pixels ? "pixels" : "chars",pixels ? "WxH" : "COLSxROWS",config_dimension_limit(pixels));
    return usage_error(topic,reason,grid);
}

static int prepare_window(int argc,cli_char **argv,cli_options *launch,bool automatic_color)
{
    window_settings *options=launch->window;
    const cli_request *request=launch->request;
    const char *topic=help_topic(request->mode);
    const bool check_config=request->mode==MODE_CHECK;
    app_log_threshold(request->level);
    app_log_color(request->color==COLOR_AUTO ? automatic_color : request->color==COLOR_ALWAYS);
    if (request->term_size>sizeof options->config.child_env)
        return usage_error(topic,"--term value too long",NULL);
    options->path=request->path;
    options->directory=request->directory;
    options->grid=request->grid;
    options->grid_pixels=request->grid_pixels;
    launch->environment=request->environment;
    launch->environment_count=(int)request->environment_count;
    options->retention=request->retention;
    options->borderless=request->borderless;
    if (request->window_mode==OPT_MAX) options->mode_override=START_MAXIMIZED;
    if (request->window_mode==OPT_FULL) options->mode_override=START_FULLSCREEN;
    if (request->application) {
        options->tui.path=request->application;
        if (request->named_app) {
            if (!config_find_app(request->application,options->app_path,sizeof options->app_path/sizeof *options->app_path)) {
                app_log(APP_ERROR,"termen: cannot find Lua application\n");
                return 2;
            }
            options->tui.path=options->app_path;
        }
        options->tui.args=(const tui_char *const *)(argv+request->first);
        options->tui.count=argc-(int)request->first;
        options->tui.pipe_io=request->pipe_io;
        options->tui.pipe_error=request->pipe_error;
        options->tui.allow_ffi=request->allow_ffi;
    }
    config_source source={.path=request->path,.checking=check_config};
#ifdef _WIN32
    source.no_config=request->no_config;
    if (request->gui && !check_config && !request->application) source.plugins=&options->plugins;
#endif
    if (!config_prepare_options(source,request->directory,NULL,&options->config,NULL,
                                check_config ? NULL : &options->host,
                                request->overrides,request->override_count)) return check_config ? 230 : 2;
#ifdef _WIN32
    if (request->opacity) options->config.opacity=request->opacity;
    options->config.center|=request->center;
    if ((request->has_x || request->has_y) && options->config.center) {
        script_close(options->host);
        return usage_error(topic,"centered window conflicts with --x or --y",NULL);
    }
    options->icon=request->icon;
    options->has_x=request->has_x;
    options->has_y=request->has_y;
    options->x=request->x;
    options->y=request->y;
    config_grid(&options->config,request->cols,request->rows);
#endif
    // A synthetic -o would enable reload and propagate to new windows.
    if (request->login) options->config.login_shell=true;
    if (options->mode_override) options->config.initial_mode=options->mode_override;
    if (request->grid && apply_grid(topic,&options->config,request->grid,request->grid_pixels)) {
        script_close(options->host);
        return 2;
    }
    if (!config_window_identity(&options->config,request->title,request->app_id)) {
        script_close(options->host);
        return usage_error(topic,"invalid window title or application ID",request->app_id ? request->app_id : request->title);
    }
    if (check_config) {
        app_log(APP_INFO,"termen: configuration valid\n");
        return 0;
    }
    if (!prepare_child_environment(launch) || (!hosted_mode && !share_prepare(request->share, request->pipe_io))) {
        free(launch->owned_environment);
        script_close(options->host);
        return 1;
    }
    launch->disposition=CLI_START_WINDOW;
    return 0;
}

static int apply_request(int argc,cli_char **argv,cli_options *options)
{
    const cli_request *request=options->request;
    const char *topic=help_topic(request->mode);
    app_log_threshold(APP_WARNING);
    const bool automatic_color=!hosted_mode && app_log_auto_color();
    app_log_color(automatic_color);
    if (!request->valid) return report_cli_error(topic,request->error);
    if (request->action==OPT_HELP) return mode_help(request->mode);
    if (request->action==OPT_VERSION)
        return puts("Termen " TERMOLE_VERSION "\n"
                        "Copyright (C) 2026 Termole contributors\n"
                        "License MIT: <https://opensource.org/license/mit>.\n"
                        "This is free software: you are free to change and redistribute it.\n"
                        "There is NO WARRANTY, to the extent permitted by law.") < 0 ? 1 : 0;
    if (request->action==OPT_LICENSES) return fputs((const char *)termole_licenses,stdout)<0 ? 1 : 0;
    if (request->mode==MODE_RELOAD) return reload_client(request->pid);
    if (request->mode==MODE_CLIENT && !hosted_mode) {
        if (request->grid && apply_grid(topic,&options->window->config,request->grid,request->grid_pixels)) return 2;
        return server_client(argc,argv,request);
    }
    if (hosted_mode || request->mode==MODE_WINDOW || request->mode==MODE_CHECK ||
        request->mode==MODE_LUA || request->mode==MODE_GUI)
        return prepare_window(argc,argv,options,automatic_color);
    if (request->mode==MODE_LIST || request->mode==MODE_INFO)
        return share_query(request->mode==MODE_LIST,request->pid,request->session_id,request->current);
    if (request->mode==MODE_SERVER) {
#ifdef __APPLE__
        return server_run(request->pid_target,NULL);
#else
        return server_run(request->pid_target,hosted_window);
#endif
    }
    return 2;
}

int parse_cli(int argc,cli_char **argv,cli_options *options)
{
    options->request=hosted_mode ? hosted_mode->request : cli_parse(argc,(const native_char *const *)argv);
    if (!options->request) return 1;
    int status=apply_request(argc,argv,options);
    // The IPC worker owns the borrowed request until this window returns.
    if (options->disposition==CLI_FINISHED) {
        if (!hosted_mode) cli_release(options->request);
        options->request=NULL;
    }
    return status;
}
