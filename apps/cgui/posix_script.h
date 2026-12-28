#pragma once
#include "common/diagnostic.h"
#include "host.h"
#include "terminal_spawn.h"
#include "platform/posix_view.h"
#include <stdlib.h>
#include <string.h>

static bool script_metadata(void *view,script_info *out)
{
    const char *title=posix_title(view,"",false);
    memcpy(out->title,title,strlen(title)+1);
    out->alternate=posix_modes(view).alternate_screen;
    posix_directory_uri(view,out->directory,sizeof out->directory);
    return true;
}

static char *script_snapshot(void *v,enum script_text source,size_t *size)
{
    if (source==SCRIPT_SELECTED) return posix_selected_text(v,size);
    return posix_snapshot_text(v,source==SCRIPT_SCROLLBACK,source==SCRIPT_OUTPUT,size);
}

static void pipe_snapshot(posix_view *v,bell_state *bell,const startup_config *cfg,unsigned action)
{
    unsigned source=termole_pipe_source(action);
    size_t size=0;
    char *data=source==1 ? posix_history_text(v,&size) :
        script_snapshot(v,(enum script_text)source,&size);
    char uri[TERMOLE_DIRECTORY_URI_CAPACITY];
    if (!posix_directory_uri(v,uri,sizeof uri)) uri[0]=0;
    pipe_jobs_send(&bell->pipes,config_pipe_command(cfg,action),data,size,cfg,uri);
    free(data);
}

static bool script_input(void *v,const char *data,size_t size)
{
    return posix_send(v,data,size);
}

static bool script_select(void *v,const int *coords,bool block)
{
    return posix_select_visible(v,coords,block);
}

static void open_terminal(posix_view *v,bell_state *bell,const cli_options *options)
{
    char uri[TERMOLE_DIRECTORY_URI_CAPACITY];
    if (!posix_directory_uri(v,uri,sizeof uri)) uri[0]=0;
    if (!spawn_terminal(bell,&options->config,uri,options->path,options->script,options->grid,options->grid_pixels,options->mode_override,hosted_mode ? server_spawn : NULL))
        app_log(APP_ERROR,"termole: cannot open new terminal\n");
}

typedef void (*notice_handler)(void *,const termole_shell_batch *,int);
static unsigned posix_tick(script_host *host,script_window *endpoint,posix_view *v,int cols,int rows,bell_state *bell,
                           const startup_config *cfg,bool focused,bool visible,uint64_t now,
                           notice_handler handle,void *desktop,unsigned *pointer_shape)
{
    termole_shell_batch batch;
    posix_take_shell_events(v,&batch);
    *pointer_shape=batch.pointer_shape;
    unsigned effects=alert_update(bell,cfg,&batch,focused,now);
    int selected=bell_filter(bell,cfg,&batch,effects,focused,visible,now);
    if (handle) handle(desktop,&batch,selected);
    bell_dispatch(bell,cfg,effects);
    script_shell_events(host,&batch,cols,rows);
    const script_io io={v,script_snapshot,free,script_input,script_select,hosted_mode!=NULL,
                        script_metadata,cols,rows,visible,endpoint};
    script_tick(host,&io);
    return effects;
}

static void posix_emit(script_host *host,posix_view *v,const char *name,int cols,int rows)
{
    (void)v;
    if (!script_queue(host,name,cols,rows)) app_log(APP_WARNING,"termole: cannot queue script event\n");
}
