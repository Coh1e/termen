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

static bool plain(toml_datum_t v)
{
    return v.type==TOML_STRING && strlen(v.u.s)==(size_t)v.u.str.len;
}

static const char *profile_pipes(startup_config *cfg,toml_datum_t table,int *line)
{
    if (table.type!=TOML_TABLE) return "unsupported table";
    for (int i=0;i<table.u.tab.size;++i) {
        const char *name=table.u.tab.key[i];
        toml_datum_t binding=table.u.tab.value[i];
        *line=binding.lineno;
        if (binding.type!=TOML_TABLE || strlen(name)!=(size_t)table.u.tab.len[i] ||
            (strcmp(name,"visible") && strcmp(name,"selected") && strcmp(name,"scrollback")))
            return "unsupported table";
        toml_datum_t key=toml_seek(binding,"key"),cmd=toml_seek(binding,"command");
        if (!plain(cmd) || !cmd.u.s[strspn(cmd.u.s," \r\n\t")]) return "pipe requires command";
        if (binding.u.tab.size>2) return "unsupported pipe field";
        if (!plain(key)) return "invalid key binding";
        *line=key.lineno;
        char chord[80]={0};
        const char *part=key.u.s;
        while (*part) {
            size_t n=strcspn(part,"+");
            bool ctrl=n==4 && !_strnicmp(part,"ctrl",4);
            if (!n || strlen(chord)+(ctrl ? 7 : n)+2>sizeof chord) return "invalid key binding";
            strncat(chord,ctrl ? "Control" : part,ctrl ? 7 : n);
            part+=n;
            if (*part) { strcat(chord,"+"); ++part; }
        }
        unsigned code,mods;
        if (!config_chord(chord,strlen(chord),&code,&mods) || !(mods&6)) return "invalid key binding";
        unsigned old=termole_shortcut(&cfg->shortcuts,code,mods);
        if (old) return termole_pipe_action(old) ? "already bound" : "built-in shortcut conflict";
        char target[32],value[TERMOLE_PIPE_BYTES+84];
        snprintf(target,sizeof target,"pipe-%s",name);
        if (strlen(cmd.u.s)>=TERMOLE_PIPE_BYTES) return "command too long";
        snprintf(value,sizeof value,"[%s] %s",cmd.u.s,chord);
        if (!config_assign(cfg,"key-bindings",target,value)) return "invalid key binding";
    }
    return NULL;
}

static bool window_values(toml_datum_t table,legacy_window *w,startup_config *cfg)
{
    bool ok=table.type==TOML_TABLE;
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
    return ok;
}

static const char *profile_values(startup_config *cfg,legacy_profile *p,toml_datum_t table,bool root,int *line)
{
    if (table.type!=TOML_TABLE) return "invalid profile";
    for (int i=0;i<table.u.tab.size;++i) {
        const char *key=table.u.tab.key[i];
        toml_datum_t v=table.u.tab.value[i];
        *line=v.lineno;
        if (strlen(key)!=(size_t)table.u.tab.len[i]) return "invalid key";
        if (root && (!strcmp(key,"profiles") || !strcmp(key,"plugins"))) continue;
        if (root && !strcmp(key,"window")) {
            if (!window_values(v,&p->window,cfg)) return "invalid window settings";
            p->window.enabled=p->window.width || p->window.height;
            cfg->has_size=!p->window.enabled;
        } else if (!strcmp(key,"pipe")) {
            if (!root) return "pipe bindings are global";
            const char *error=profile_pipes(cfg,v,line);
            if (error) return error;
        } else if (!strcmp(key,"program")) {
            if (!plain(v) || !*v.u.s || !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,v.u.s,-1,
                    p->program,4096)) return "invalid program";
        } else if (!strcmp(key,"args") || !strcmp(key,"env")) {
            if (v.type!=TOML_ARRAY) return "expected array";
            bool args=!strcmp(key,"args");
            int used=0;
            if (args) p->count=0;
            for (int j=0;j<v.u.arr.size;++j) {
                toml_datum_t item=v.u.arr.elem[j];
                if (!plain(item)) return "expected string";
                if (args) {
                    if (used>=32768 || p->count>=256) return "too many arguments";
                    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,item.u.s,-1,p->storage+used,32768-used);
                    if (!n) return "invalid argument";
                    p->args[p->count++]=p->storage+used;
                    used+=n;
                } else {
                    char *sep=strchr(item.u.s,'=');
                    if (!sep) return "invalid environment";
                    *sep=0;
                    bool ok=config_assign(cfg,"environment",item.u.s,sep+1);
                    *sep='=';
                    if (!ok) return "invalid environment";
                }
            }
        } else if (v.type==TOML_INT64 && (!strcmp(key,"columns") || !strcmp(key,"rows") || !strcmp(key,"font_size"))) {
            legacy_window ignored={0};
            if (!number(&ignored,cfg,key,v.u.int64)) return "invalid number";
            if (strcmp(key,"font_size")) cfg->has_size=true;
        } else if (!plain(v) || !text_option(cfg,key,v.u.s)) return "unsupported setting";
    }
    return NULL;
}

// Validate all plugin paths before running any code, including inactive profiles.
static const char *profile_plugins(toml_datum_t root,const wchar_t *path,legacy_profile *profile,int *line)
{
    toml_datum_t profiles=toml_seek(root,"profiles");
    if (profiles.type==TOML_TABLE) for (int i=0;i<profiles.u.tab.size;++i) {
        toml_datum_t entry=profiles.u.tab.value[i];
        if (entry.type!=TOML_TABLE) continue;
        toml_datum_t nested=toml_seek(entry,"plugins");
        if (nested.type!=TOML_UNKNOWN) {
            *line=nested.lineno;
            return "plugins must be global";
        }
    }
    toml_datum_t paths=toml_seek(root,"plugins");
    if (paths.type==TOML_UNKNOWN) return NULL;
    *line=paths.lineno;
    if (paths.type!=TOML_ARRAY) return "expected plugin array";
    wchar_t resolved[4096];
    for (int i=0;i<paths.u.arr.size;++i) {
        toml_datum_t item=paths.u.arr.elem[i];
        if (!plain(item) || !plugin_path(path,item.u.s,resolved,4096))
            return "plugins require local .js paths";
    }
    for (int i=0;i<paths.u.arr.size;++i)
        if (plugin_path(path,paths.u.arr.elem[i].u.s,resolved,4096)) plugins_add(&profile->plugins,resolved);
    return NULL;
}

bool load_legacy_profile(const wchar_t *path,const wchar_t *name,legacy_profile *p,startup_config *cfg)
{
    memset(p,0,sizeof *p);
    FILE *f=_wfopen(path,L"rb");
    if (!f) return !name;
    toml_result_t parsed=toml_parse_file(f);
    fclose(f);
    toml_datum_t root=parsed.toptab;
    if (!name && parsed.ok && toml_seek(root,"profiles").type==TOML_UNKNOWN &&
        toml_seek(root,"plugins").type==TOML_UNKNOWN && toml_seek(root,"window").type==TOML_UNKNOWN &&
        toml_seek(root,"pipe").type==TOML_UNKNOWN && toml_seek(root,"columns").type==TOML_UNKNOWN &&
        toml_seek(root,"rows").type==TOML_UNKNOWN && toml_seek(root,"font_size").type==TOML_UNKNOWN) {
        toml_free(parsed);
        return true;
    }
    if (!config_read_text("",cfg)) { toml_free(parsed); return false; }
    int line=1;
    const char *error=NULL;
    if (!parsed.ok) {
        sscanf(parsed.errmsg,"(line %d)",&line);
        error=parsed.errmsg;
    } else error=profile_values(cfg,p,root,true,&line);
    if (!error && name) {
        toml_datum_t profiles=toml_seek(root,"profiles");
        error="unknown profile";
        if (profiles.type==TOML_TABLE) for (int i=0;i<profiles.u.tab.size;++i) {
            wchar_t key[512];
            if (strlen(profiles.u.tab.key[i])==(size_t)profiles.u.tab.len[i] &&
                MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,profiles.u.tab.key[i],-1,key,512) &&
                !wcscmp(name,key)) {
                error=profile_values(cfg,p,profiles.u.tab.value[i],false,&line);
                break;
            }
        }
    }
    if (!error) error=profile_plugins(root,path,p,&line);
    if (error) {
        fprintf(stderr,"termole: configuration error %ls:%d: %s\n",path,line,error);
        memset(p,0,sizeof *p);
    }
    toml_free(parsed);
    p->active=true;
    return !error || config_read_text("",cfg);
}

static bool load_window(const wchar_t *path,legacy_window *w,startup_config *cfg)
{
    FILE *f=_wfopen(path,L"rb");
    if (!f) return false;
    toml_result_t parsed=toml_parse_file(f);
    fclose(f);
    if (!parsed.ok) return false;
    toml_datum_t table=toml_seek(parsed.toptab,"window");
    bool ok=parsed.toptab.u.tab.size==1 && window_values(table,w,cfg);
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
