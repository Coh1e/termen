#include "host.h"
#include "gui/keyboard.h"
#include <string.h>
#ifdef _WIN32
#define PATH(s) L##s
#else
#define PATH(s) s
#endif
#include "check.h"

static startup_config cfg,next;
static const char *target(unsigned key)
{
    unsigned action=termole_bound_action(&cfg.shortcuts,key,0);
    const regex_rule *rule=regex_bound_rule(&cfg.rules,action);
    return rule ? regex_value(&cfg.rules,rule->name) : "";
}

int regex_config(int argc,char **argv)
{
    const char *forward="local cfg={key_bindings={regex_launch='[hashes] F8'},"
        "mouse_bindings={regex_copy='[hashes] Alt+BTN_LEFT'},"
        "['regex:hashes']={regex='([0-9a-f]{7,40})'}} ";
    char text[512];
    snprintf(text,sizeof text,"%sreturn cfg",forward);
    CHECK(!config_lua_text(text,&cfg));
    snprintf(text,sizeof text,"%scfg['regex:hashes'].launch='tool.exe ${match}' "
             "cfg.url={regex='(https?://[^ ]+)'} return cfg",forward);
    CHECK(config_lua_text(text,&cfg));
    CHECK(!strcmp(target(119),"hashes"));
    unsigned mouse_action=mouse_lookup(&cfg.mouse,0,KM_ALT,1);
    CHECK(regex_bound_rule(&cfg.rules,mouse_action)==&cfg.rules.entries[0]);
    CHECK(!termole_regex_launch(mouse_action));
    CHECK(termole_regex_launch(termole_bound_action(&cfg.shortcuts,119,0)));
    CHECK(config_assign(&cfg,"regex:hashes","regex","(x)"));
    CHECK(!strcmp(regex_value(&cfg.rules,cfg.rules.url),"(https?://[^ ]+)"));
    CHECK(!strcmp(regex_value(&cfg.rules,cfg.rules.entries[0].launch),"tool.exe ${match}"));
    CHECK(config_assign(&cfg,"key-bindings","regex-launch","[missing] F8"));
    CHECK(!config_valid_settings(&cfg));
    CHECK(config_assign(&cfg,"key-bindings","regex-launch","none"));
    CHECK(config_valid_settings(&cfg));
    CHECK(!config_assign(&cfg,"regex:a.b","regex","(x)"));
    CHECK(!config_assign(&cfg,"regex:bad","launch","${match} arg"));
    CHECK(!config_assign(&cfg,"url","regex","abc"));
    memset(&cfg,0,sizeof cfg);
    script_host *host=NULL;
    script_io io={0};
    CHECK(config_prepare_live(PATH("regex-list.lua"),NULL,NULL,&cfg,NULL,&host));
    script_bind(host,&cfg);
    CHECK(!strcmp(target(112),"first") && !strcmp(target(113),"second"));
    CHECK(script_queue(host,"ready",80,24));
    script_tick(host,&io);
    CHECK(script_take(host,&next)==SCRIPT_NONE);
    CHECK(!strcmp(target(113),"second") && !*target(114));
    const char *duplicates[]={"[first] F3","[second] F3"};
    CHECK(!config_pipe_targets(&cfg,"regex-copy",duplicates,2));
    CHECK(!strcmp(target(113),"second"));
    CHECK(config_assign(&cfg,"key-bindings","regex-copy","none") && !*target(113));
    CHECK(config_valid_settings(&cfg));
    const char *mouse[]={"[one] BTN_EXTRA","[two] BTN_EXTRA"};
    CHECK(!config_mouse_targets(&cfg,"pipe-visible",mouse,2) || !config_valid_settings(&cfg));
    script_close(host);
    host=NULL;
    memset(&cfg,0,sizeof cfg);
    CHECK(config_prepare_live(PATH("regex-update.lua"),NULL,NULL,&cfg,NULL,&host));
    script_bind(host,&cfg);
    CHECK(script_queue(host,"ready",80,24));
    script_tick(host,&io);
    CHECK(script_take(host,&next)==SCRIPT_SETTINGS);
    CHECK(next.rules.count==1 && !strcmp(next.title,"valid"));
    CHECK(!strcmp(regex_value(&next.rules,next.rules.entries[0].name),"keep"));
    CHECK(!strcmp(regex_value(&next.rules,next.rules.entries[0].pattern),"item([0-9]+)"));
    script_close(host);
    return 0;
}
