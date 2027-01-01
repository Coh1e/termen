#include "host.h"
#include "module_url.h"
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define ENTRY L"entry/init.lua"
#else
#define ENTRY "entry/init.lua"
#endif
#include "check.h"

static bool save(const char *data)
{
    FILE *f=fopen("entry/value.lua","wb");
    if (!f) return false;
    int status=fputs(data,f);
    return fclose(f)==0 && status>=0;
}

int module_imports(int argc,char **argv)
{
#ifdef _WIN32
    const char *paths[]={"D:/扩展/色 #%.lua","//host/share/a%.lua","C:/x+y.lua"};
    const char *invalid[]={"file:///relative","file://./pipe/x","file://host/C:/x","file:///C:/x:y",
        "file:///C:/%5C","file:///C:/%22","file:///C:/a\\b","file:///C:/%","file:///C:/%0g",
        "file:///C:/%00","file:///C:/%ff","file:///C:/%2f","file:///C:/x?query","file:///C:/x#hash"};
    char *unc=module_url("//?/UNC/host/share/a%.lua"),*drive=module_url("//?/D:/x#.lua");
    CHECK(unc && !strcmp(unc,"file://host/share/a%25.lua"));
    CHECK(drive && !strcmp(drive,"file:///D:/x%23.lua"));
    free(unc); free(drive);
    char *local=module_path("FILE://localhost/D:/x.lua");
    CHECK(local && !strcmp(local,"D:/x.lua"));
#else
    const char *paths[]={"/扩展/色 #%.lua","/x+y.lua","/q?\\file"};
    const char *invalid[]={"file://host/path","file:///%","file:///%0g","file:///%00","file:///%ff",
        "file:///%2f","file:///x?query","file:///x#hash"};
    char *local=module_path("FILE://localhost/x.lua");
    CHECK(local && !strcmp(local,"/x.lua"));
#endif
    free(local);
    CHECK(!module_path("file:") && !module_path("file://") && !module_path("file:////host/share") &&
          !module_path("file://user@host/share/a"));
    for (size_t i=0;i<sizeof paths/sizeof *paths;++i) {
        char *url=module_url(paths[i]);
        CHECK(url);
        char *path=module_path(url);
        CHECK(path && !strcmp(path,paths[i]));
        free(path); free(url);
    }
    for (size_t i=0;i<sizeof invalid/sizeof *invalid;++i) CHECK(!module_path(invalid[i]));
    static startup_config cfg,next;
    script_host *first=NULL,*candidate=NULL;
    CHECK(config_lua_text("",&cfg));
    FILE *file=fopen("entry/limit.bin","wb");
    CHECK(file && !fseek(file,1048575,SEEK_SET) && fputc(255,file)==255 && !fclose(file));
    file=fopen("entry/large.bin","wb");
    CHECK(file && !fseek(file,1048576,SEEK_SET) && fputc(0,file)==0 && !fclose(file));
    CHECK(save("return 1"));
    CHECK(!remove("entry/value.lua"));
    CHECK(!config_prepare_live(ENTRY,NULL,NULL,&cfg,NULL,&first) && !first);
    CHECK(save("assert(not once) once=true return 6"));
    CHECK(config_prepare_live(ENTRY,NULL,NULL,&cfg,NULL,&first) && cfg.scroll_multiplier==6);
    script_bind(first,&cfg);
    const char *bad[]={"local =","\xff","error('bad') return 7"};
    for (size_t i=0;i<sizeof bad/sizeof *bad;++i) {
        CHECK(save(bad[i]));
        CHECK(!config_prepare_live(ENTRY,NULL,NULL,&cfg,first,&candidate) && !candidate && cfg.scroll_multiplier==6);
    }
    CHECK(save("return 8"));
    next=cfg;
    CHECK(config_prepare_live(ENTRY,NULL,NULL,&next,first,&candidate) && next.scroll_multiplier==8 && cfg.scroll_multiplier==6);
    script_close(candidate);
    script_io io={0};
    script_tick(first,&io);
    CHECK(script_take(first,&next)==SCRIPT_SETTINGS && !strcmp(next.title,"read"));
    script_close(first);
    return 0;
}
