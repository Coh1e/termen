#include "plugins.h"
#include "script/plugin.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static termole_script *load_plugin(const wchar_t *path)
{
    FILE *f=_wfopen(path,L"rb");
    const size_t limit=1024*1024;
    char *source=f ? malloc(limit+1) : NULL;
    size_t n=source ? fread(source,1,limit+1,f) : 0;
    bool ok=source && n<=limit && !ferror(f);
    if (f) fclose(f);
    char *error=NULL;
    termole_script *plugin=NULL;
    char name[16384];
    if (!ok || !WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,path,-1,name,sizeof name,NULL,NULL) ||
        termole_plugin_load(name,source,n,&plugin,&error)!=TERMOLE_STATUS_OK)
        fprintf(stderr,"termen: plugin %ls: %s\n",path,error ? error : "cannot load local script (maximum 1 MiB)");
    termole_free(error);
    free(source);
    return plugin;
}

static void release_paths(selection_plugins *plugins)
{
    if (!plugins->paths) return;
    for (size_t i=0;plugins->paths[i];++i) free(plugins->paths[i]);
    free(plugins->paths);
    plugins->paths=NULL;
}

void plugins_activate(selection_plugins *plugins)
{
    if (!plugins->paths) return;
    size_t count=0;
    while (plugins->paths[count]) ++count;
    plugins->items=calloc(count,sizeof *plugins->items);
    if (!plugins->items) fprintf(stderr,"termen: insufficient memory for plugins\n");
    else for (size_t i=0;i<count;++i) {
        termole_script *plugin=load_plugin(plugins->paths[i]);
        if (plugin) plugins->items[plugins->count++]=plugin;
    }
    release_paths(plugins);
}

void plugins_close(selection_plugins *plugins)
{
    for (unsigned i=0;i<plugins->count;++i) termole_script_destroy(plugins->items[i]);
    release_paths(plugins);
    free(plugins->items);
    *plugins=(selection_plugins){0};
}
