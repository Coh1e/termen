#include "legacy_window.h"
#include <windows.h>
#include <tomlc17.h>
#include <string.h>
#include <stdlib.h>

static bool number(legacy_window *w,startup_config *cfg,const char *key,int64_t n)
{
    if (!strcmp(key,"width") && n>=200 && n<=10000) w->width=(unsigned)n;
    else if (!strcmp(key,"height") && n>=120 && n<=10000) w->height=(unsigned)n;
    else if (!strcmp(key,"opacity") && n>=10 && n<=100) w->opacity=(unsigned)n;
    else if (!strcmp(key,"columns") && n>=1 && n<=1000) cfg->columns=(uint16_t)n;
    else if (!strcmp(key,"rows") && n>=1 && n<=1000) cfg->rows=(uint16_t)n;
    else if (!strcmp(key,"font_size") && n>=8 && n<=96) cfg->pixels=(uint32_t)n;
    else return false;
    return true;
}

static bool text_option(startup_config *cfg,const char *key,const char *s)
{
    if (!strcmp(key,"theme")) {
        if (strcmp(s,"light") && strcmp(s,"dark") && strcmp(s,"system")) return false;
        cfg->initial_light=!strcmp(s,"light");
        config_set_theme(cfg,cfg->initial_light);
        return true;
    }
    if (!strcmp(key,"title") && strlen(s)<sizeof cfg->title) {
        strcpy(cfg->title,s);
        cfg->has_title=cfg->locked_title=true;
        return true;
    }
    if (!strcmp(key,"font") && *s && strlen(s)<sizeof cfg->families) {
        strcpy(cfg->families,s);
        return true;
    }
    return false;
}

static bool load_window(const wchar_t *path,legacy_window *w,startup_config *cfg)
{
    FILE *f=_wfopen(path,L"rb");
    if (!f) return false;
    toml_result_t parsed=toml_parse_file(f);
    fclose(f);
    if (!parsed.ok) return false;
    toml_datum_t table=toml_seek(parsed.toptab,"window");
    bool ok=parsed.toptab.u.tab.size==1 && table.type==TOML_TABLE;
    for (int i=0;ok && i<table.u.tab.size;++i) {
        const char *key=table.u.tab.key[i];
        toml_datum_t value=table.u.tab.value[i];
        if (strlen(key)!=(size_t)table.u.tab.len[i]) ok=false;
        else if (value.type==TOML_INT64) ok=number(w,cfg,key,value.u.int64);
        else if (value.type==TOML_STRING)
            ok=strlen(value.u.s)==(size_t)value.u.str.len && text_option(cfg,key,value.u.s);
        else if (value.type!=TOML_BOOLEAN) ok=false;
        else if (!strcmp(key,"center")) w->center=value.u.boolean;
        else if (!strcmp(key,"decorations")) w->borderless=!value.u.boolean;
        else if (!strcmp(key,"borderless")) w->borderless=value.u.boolean;
        else ok=false;
    }
    toml_free(parsed);
    return ok;
}

bool parse_legacy_window(int argc,wchar_t **argv,legacy_window *w,startup_config *cfg,int *first)
{
    if (!config_read_text("",cfg)) return false;
    *w=(legacy_window){.enabled=true,.width=1000,.height=640};
    // Parse the file before applying any explicit CLI settings, regardless of order.
    for (int pass=0;pass<2;++pass) {
        int i=2;
        for (;i<argc;++i) {
            const wchar_t *arg=argv[i];
            if (!wcscmp(arg,L"--")) { ++i; break; }
            if (!wcscmp(arg,L"--smoke")) { w->smoke=true; continue; }
            if (!wcscmp(arg,L"--borderless")) { if (pass) w->borderless=true; continue; }
            if (!wcscmp(arg,L"--center")) { if (pass) w->center=true; continue; }
            if (!wcscmp(arg,L"--no-config")) continue;
            if (wcsncmp(arg,L"--",2)) return false;
            const wchar_t *end=wcschr(arg,L'=');
            size_t n=end ? (size_t)(end-arg) : wcslen(arg);
            if (n<=2 || n>32) return false;
            char key[32]={0};
            for (size_t k=2;k<n;++k) {
                if ((unsigned)arg[k]>127) return false;
                key[k-2]=arg[k]=='-' ? '_' : (char)arg[k];
            }
            const wchar_t *value=end ? end+1 : ++i<argc ? argv[i] : NULL;
            if (!value || !*value) return false;
            if (!strcmp(key,"config")) {
                if (!pass && !load_window(value,w,cfg)) return false;
            } else if (pass) {
                if (!strcmp(key,"program")) w->program=value;
                else if (!strcmp(key,"font") || !strcmp(key,"title") || !strcmp(key,"theme")) {
                    char utf8[1024];
                    if (!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value,-1,utf8,sizeof utf8,NULL,NULL) ||
                        !text_option(cfg,key,utf8)) return false;
                } else {
                    wchar_t *tail;
                    long v=wcstol(value,&tail,10);
                    if (*tail || !number(w,cfg,key,v)) return false;
                }
            }
        }
        *first=i;
    }
    return true;
}
