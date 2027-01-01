#include "host.h"
#include "common/diagnostic.h"

bool config_prepare(const config_char *path, const config_char *script,
                    const startup_config *previous, startup_config *next)
{
    return config_prepare_live(path,script,NULL,previous,next,NULL,NULL);
}

bool config_prepare_live(const config_char *path, const config_char *script, const config_char *directory,
                         const startup_config *previous, startup_config *next, script_host *active, script_host **host)
{
    config_source source={.path=path,.no_config=previous && previous->no_config};
    return config_prepare_options(source,script,directory,previous,next,active,host,
                                  previous ? previous->overrides : NULL,
                                  previous ? previous->override_count : 0);
}

bool config_prepare_options(config_source source, const config_char *script, const config_char *directory,
                         const startup_config *previous, startup_config *next, script_host *active, script_host **host,
                         const config_char *const *items, size_t count)
{
    // Stream callbacks belong to the current host and cannot move to a new one.
    if (script_has_streams(active)) {
        app_log(APP_ERROR,"termen: Pipe tasks active. Retry reload after they finish.\n");
        return false;
    }
    startup_config candidate;
    if (!config_begin(source,previous,&candidate)) return false;
    script_host *loaded=NULL;
    enum script_load_mode mode=source.checking ? SCRIPT_CHECK : previous ? SCRIPT_RELOADING : SCRIPT_START;
    if (script && !script_load_candidate(active,script,&candidate,&loaded,mode)) return false;
    if (!config_finish(&candidate,previous,directory,items,count)) {
        script_close(loaded);
        return false;
    }
    *next=candidate;
    if (host) *host=loaded;
    else script_close(loaded);
    return true;
}
