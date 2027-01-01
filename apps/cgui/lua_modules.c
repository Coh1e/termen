#include "lua_modules.h"
#include "script_files.h"
#include "module_url.h"
#include <lauxlib.h>
#include <stdlib.h>
#include <string.h>
#include "termen_lua.h"
#ifdef _WIN32
#include <windows.h>
#endif

static const char *file_path(lua_State *L)
{
    size_t n;
    luaL_checktype(L,1,LUA_TSTRING);
    const char *path=luaL_checklstring(L,1,&n);
    if (!n || memchr(path,0,n) || !module_utf8(path,n) || strchr("/\\ .",path[n-1]))
        luaL_error(L,"invalid file path");
    const char *base=lua_tostring(L,lua_upvalueindex(1));
#ifdef _WIN32
    if (!strncmp(path,"//?/UNC/",8)) return lua_pushfstring(L,"//%s",path+8);
    if (!strncmp(path,"//?/",4)) path+=4;
    const char *colon=strchr(path,':');
    if (colon && (colon!=path+1 || strchr(colon+1,':') || (path[2]!='/' && path[2]!='\\')))
        luaL_error(L,"invalid drive path");
    if (!colon && (*path=='/' || *path=='\\') && path[1]!=path[0])
        luaL_error(L,"expected an absolute or entry-relative path");
    if (colon || *path=='/' || *path=='\\') return path;
    if (!strncmp(base,"//?/UNC/",8)) return lua_pushfstring(L,"//%s%s",base+8,path);
    if (!strncmp(base,"//?/",4)) base+=4;
#else
    if (*path=='/') return path;
#endif
    return lua_pushfstring(L,"%s%s",base,path);
}

static int file_read(lua_State *L)
{
    int text=lua_toboolean(L,2);
    const char *path=file_path(L);
    size_t cap=1024*1024+1;
    char *buffer=lua_newuserdata(L,cap);
    FILE *file=script_open_source(path);
    if (!file) return luaL_error(L,"cannot open file '%s'",path);
    size_t n=fread(buffer,1,cap,file);
    int failed=ferror(file);
    fclose(file);
    if (failed || n==cap) return luaL_error(L,"cannot read file or file exceeds 1 MiB");
    if (text && !module_utf8(buffer,n)) return luaL_error(L,"invalid UTF-8 file");
    lua_pushlstring(L,buffer,n);
    return 1;
}

static int file_write(lua_State *L)
{
    size_t length;
    luaL_checktype(L,2,LUA_TSTRING);
    const char *bytes=luaL_checklstring(L,2,&length);
    if (length>1024*1024) return luaL_error(L,"file exceeds 1 MiB");
    const char *error=script_replace_file(file_path(L),bytes,length);
    if (error) return luaL_error(L,"write_file: %s",error);
    return 0;
}

static int user_path(lua_State *L)
{
    static const char *const types[]={"config","data","cache","state",NULL};
    int kind=luaL_checkoption(L,1,NULL,types);
#ifdef _WIN32
    static const wchar_t *const vars[]={L"XDG_CONFIG_HOME",L"XDG_DATA_HOME",L"XDG_CACHE_HOME",L"XDG_STATE_HOME"};
    const wchar_t *path=_wgetenv(vars[kind]);
    if (!path || !*path) path=_wgetenv(kind==0 ? L"APPDATA" : L"LOCALAPPDATA");
    if (!path || !*path) return luaL_error(L,"missing user directory");
    int length=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,path,-1,NULL,0,NULL,NULL);
    if (length<=0) return luaL_error(L,"invalid user directory");
    char *base=lua_newuserdata(L,length);
    WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,path,-1,base,length,NULL,NULL);
    for (char *p=base; *p; ++p) if (*p=='\\') *p='/';
    lua_pushfstring(L,"%s/termen",base);
#else
    static const char *const vars[]={"XDG_CONFIG_HOME","XDG_DATA_HOME","XDG_CACHE_HOME","XDG_STATE_HOME"};
    static const char *const fallback[]={".config",".local/share",".cache",".local/state"};
    const char *base=getenv(vars[kind]);
    if (base && *base=='/') lua_pushfstring(L,"%s/termen",base);
    else {
        const char *home=getenv("HOME");
        if (!home || *home!='/') return luaL_error(L,"missing home directory");
        lua_pushfstring(L,"%s/%s/termen",home,fallback[kind]);
    }
#endif
    return 1;
}

static int valid_utf8(lua_State *L)
{
    size_t length;
    const char *text=luaL_checklstring(L,1,&length);
    lua_pushboolean(L,module_utf8(text,length));
    return 1;
}

static void metadata(lua_State *L,const char *filename,int main)
{
    lua_newtable(L);
    lua_pushboolean(L,main); lua_setfield(L,-2,"main");
    lua_pushstring(L,filename); lua_setfield(L,-2,"filename");
    const char *slash=strrchr(filename,'/');
    lua_pushlstring(L,filename,slash ? (size_t)(slash-filename) : 0);
    lua_setfield(L,-2,"dirname");
    char *url=module_url(filename);
    lua_pushstring(L,url);
    free(url);
    lua_setfield(L,-2,"url");
#ifdef _WIN32
    lua_pushboolean(L,1);
#else
    lua_pushboolean(L,0);
#endif
    lua_setfield(L,-2,"windows");
}

static char *canonical_name(const char *path)
{
#ifdef _WIN32
    wchar_t *wide=script_wide_path(path);
    char *canonical=wide ? script_path(wide) : NULL;
    free(wide);
    return canonical;
#else
    return script_path(path);
#endif
}

static int load_module(lua_State *L)
{
    const char *base=lua_tostring(L,lua_upvalueindex(1));
    size_t n;
    const char *name=luaL_checklstring(L,1,&n);
    if (!n || strlen(name)!=n || !module_utf8(name,n)) return luaL_error(L,"invalid module name");
    const char *directory=lua_toboolean(L,2) ? "plugins" : "lua";
    int checking=lua_toboolean(L,3);
    int direct=lua_toboolean(L,4);
    const char *suffixes[]={".lua","/init.lua"};
    for (unsigned i=0;i<(direct ? 1u : 2u);++i) {
        const char *path;
        if (!direct) path=lua_pushfstring(L,"%s%s/%s%s",base,directory,name,suffixes[i]);
        else if (!strncmp(name,"file:",5)) {
            char *decoded=module_path(name);
            if (!decoded) return luaL_error(L,"invalid module URL");
            lua_pushstring(L,decoded);
            free(decoded);
            path=lua_tostring(L,-1);
        } else path=file_path(L);
        char *canonical=canonical_name(path);
        if (!canonical) continue;
        lua_pushstring(L,canonical);
        free(canonical);
        const char *file=lua_tostring(L,-1);
        size_t size=strlen(file);
        if (size<4 || strcmp(file+size-4,".lua")) return luaL_error(L,"expected a Lua module");
        if (checking) {
            FILE *stream=script_open_source(file);
            if (!stream) continue;
            fclose(stream);
            lua_pushboolean(L,1);
            return 1;
        }
        const char *label=lua_pushfstring(L,"@%s",file);
        size_t length;
        char *text=script_source(file,&length);
        if (!text) return luaL_error(L,"cannot read module '%s'",file);
        int status=luaL_loadbufferx(L,text,length,label,"t");
        free(text);
        if (status) return lua_error(L);
        metadata(L,file,0);
        return 2;
    }
    return luaL_error(L,"cannot load module '%s' from %s%s",name,base,directory);
}

int lua_modules_open(script_vm *vm, const char *entry)
{
    lua_State *L = script_vm_state(vm);
    const char *slash = strrchr(entry, '/');
    size_t prefix=slash ? (size_t)(slash-entry+1) : 0;
    metadata(L,entry,1);
    lua_setfield(L,-2,"entry");
    lua_pushcfunction(L,user_path);
    lua_setfield(L,-2,"path");
    lua_pushlstring(L,entry,prefix);
    lua_pushcclosure(L,file_read,1);
    lua_setfield(L,-2,"read");
    lua_getfield(L,-1,"checking");
    int checking=lua_toboolean(L,-1);
    lua_pop(L,1);
    if (!checking) {
        lua_pushlstring(L,entry,prefix);
        lua_pushcclosure(L,file_write,1);
        lua_setfield(L,-2,"write_file");
    }
    int status=luaL_loadbufferx(L,(const char *)termen_json,sizeof(termen_json),"@termen/json.lua","t");
    if (status) return status;
    lua_pushcfunction(L,valid_utf8);
    status=script_vm_call(vm,1,1,1000);
    if (status) return status;
    lua_setfield(L,-2,"json");
    lua_pushcfunction(L,valid_utf8);
    lua_setfield(L,-2,"valid_utf8");
    lua_getfield(L,-1,"tty");
    int application=lua_toboolean(L,-1);
    lua_pop(L,1);
    if (application) {
        status=luaL_loadbufferx(L,(const char *)termen_ui,sizeof(termen_ui),"@termen/ui.lua","t");
        if (status) return status;
        lua_setfield(L,-2,"ui");
    }
    status = luaL_loadbufferx(L, (const char *)termen_init, sizeof(termen_init),
                                  "@termen/init.lua", "t");
    if (status) return status;
    lua_pushlstring(L, entry, slash ? (size_t)(slash - entry + 1) : 0);
    lua_pushcclosure(L, load_module, 1);
    lua_pushvalue(L, -3);
    lua_remove(L, -4);
    return script_vm_call(vm, 2, 1, 1000);
}
