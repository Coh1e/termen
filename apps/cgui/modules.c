#define _XOPEN_SOURCE 700
#include "modules.h"
#include "module_url.h"
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>

static wchar_t *wide_path(const char *name)
{
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name, -1, NULL, 0);
    if (!n) return NULL;
    wchar_t *path = malloc((size_t)n * sizeof(*path));
    if (!path) return NULL;
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name, -1, path, n)) {
        free(path);
        return NULL;
    }
    for (int i = 0; i < n; ++i) if (path[i] == '/') path[i] = L'\\';
    return path;
}
#endif

/* Use the filesystem spelling for cache keys, including the entry module. */
char *script_path(const config_char *path)
{
#ifdef _WIN32
    wchar_t *absolute = _wfullpath(NULL, path, 0);
    if (!absolute) return NULL;
    HANDLE file = CreateFileW(absolute, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE |
        FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    free(absolute);
    if (file == INVALID_HANDLE_VALUE) return NULL;
    DWORD cap = GetFinalPathNameByHandleW(file, NULL, 0, 0);
    wchar_t *final = cap ? malloc((size_t)cap * sizeof(*final)) : NULL;
    DWORD size = final ? GetFinalPathNameByHandleW(file, final, cap, 0) : 0;
    CloseHandle(file);
    if (!size || size >= cap) { free(final); return NULL; }
    int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, final, -1, NULL, 0, NULL, NULL);
    char *name = n ? malloc(n) : NULL;
    if (name && !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, final, -1, name, n, NULL, NULL)) {
        free(name);
        name = NULL;
    }
    free(final);
    if (name) for (char *p = name; *p; ++p) if (*p == '\\') *p = '/';
    return name;
#else
    return realpath(path, NULL);
#endif
}

static FILE *open_source(const char *name)
{
#ifdef _WIN32
    wchar_t *path = wide_path(name);
    if (!path) return NULL;
    FILE *file = _wfopen(path, L"rb");
    free(path);
#else
    FILE *file = fopen(name, "rb");
#endif
    return file;
}

char *script_source(const char *name, size_t *length)
{
    FILE *file=open_source(name);
    if (!file) return NULL;
    const size_t cap = 1024 * 1024 + 1;
    char *source = malloc(cap);
    if (!source) { fclose(file); return NULL; }
    *length = fread(source, 1, cap, file);
    bool ok = !ferror(file) && *length < cap && !memchr(source, 0, *length) && module_utf8(source,*length);
    fclose(file);
    if (!ok) { free(source); return NULL; }
    source[*length] = 0;
    return source;
}

static char *resolve_file(JSContext *ctx,const char *base,const char *name,bool module)
{
    if (!module_utf8(name,strlen(name))) {
        JS_ThrowReferenceError(ctx,"invalid UTF-8 path");
        return NULL;
    }
    const char *slash = strrchr(base, '/');
    bool relative=!strncmp(name,"./",2) || !strncmp(name,"../",3);
#ifdef _WIN32
    relative=relative || !strncmp(name,".\\",2) || !strncmp(name,"..\\",3);
    bool absolute=(name[0] && name[1]==':' && (name[2]=='/' || name[2]=='\\')) ||
                  !strncmp(name,"//",2) || !strncmp(name,"\\\\",2);
#else
    bool absolute=name[0]=='/';
#endif
    if (!module && !absolute) {
        if (strchr(name,':') || *name=='/' || *name=='\\') {
            JS_ThrowTypeError(ctx,"expected entry-relative file path");
            return NULL;
        }
        relative=true;
    }
    char *decoded=NULL;
    if (!absolute && !relative) {
        decoded=module_path(name);
        if (!decoded) {
            JS_ThrowReferenceError(ctx,"expected a local module path or file URL: %s",name);
            return NULL;
        }
    }
    if (relative && !slash) {
        JS_ThrowReferenceError(ctx,"missing module base");
        return NULL;
    }
    size_t prefix=relative ? (size_t)(slash+1-base) : 0;
    const char *path=decoded ? decoded : name;
    size_t size=strlen(path)+1;
    char *joined=js_malloc(ctx,prefix+size);
    if (joined) {
        memcpy(joined,base,prefix);
        memcpy(joined+prefix,path,size);
    }
    free(decoded);
    if (!joined) return NULL;
#ifdef _WIN32
    for (char *p=joined;*p;++p) if (*p=='\\') *p='/';
    /* Extended-length Windows paths do not collapse dot components. */
    const char *plain = joined;
    if (!strncmp(joined, "//?/UNC/", 8)) {
        joined[6] = '/';
        plain += 6;
    } else if (!strncmp(joined, "//?/", 4)) plain += 4;
    wchar_t *wide = wide_path(plain);
    char *canonical = wide ? script_path(wide) : NULL;
    free(wide);
#else
    char *canonical = script_path(joined);
#endif
    js_free(ctx, joined);
    if (!canonical) {
        JS_ThrowReferenceError(ctx, "cannot resolve %s from %s", name, base);
        return NULL;
    }
    char *result = js_strdup(ctx, canonical);
    free(canonical);
    return result;
}

static char *normalize(JSContext *ctx,const char *base,const char *name,void *opaque)
{
    (void)opaque;
    return resolve_file(ctx,base,name,true);
}

JSValue script_read_file(JSContext *ctx,const char *entry,const char *path,bool text)
{
    const char *leaf=path;
    for (const char *p=path;*p;++p)
        if (*p=='/' || *p=='\\') leaf=p+1;
    if (!*leaf || !strcmp(leaf,".") || !strcmp(leaf,".."))
        return JS_ThrowTypeError(ctx,"expected file path");
    char *name=resolve_file(ctx,entry,path,false);
    if (!name) return JS_EXCEPTION;
    FILE *file=open_source(name);
    js_free(ctx,name);
    if (!file) return JS_ThrowInternalError(ctx,"cannot open file");
    const size_t cap=1024*1024+1;
    unsigned char *buffer=js_malloc(ctx,cap);
    if (!buffer) { fclose(file); return JS_EXCEPTION; }
    size_t n=fread(buffer,1,cap,file);
    bool ok=!ferror(file);
    fclose(file);
    JSValue value;
    if (!ok) value=JS_ThrowInternalError(ctx,"cannot read file");
    else if (n==cap) value=JS_ThrowRangeError(ctx,"file exceeds 1 MiB");
    else if (!text) value=JS_NewArrayBufferCopy(ctx,buffer,n);
    else if (!module_utf8((const char *)buffer,n)) value=JS_ThrowTypeError(ctx,"invalid UTF-8 file");
    else value=JS_NewStringLen(ctx,(const char *)buffer,n);
    js_free(ctx,buffer);
    return value;
}

static bool meta_property(JSContext *ctx,JSValueConst meta,const char *key,JSValue value)
{
    return !JS_IsException(value) && JS_DefinePropertyValueStr(ctx,meta,key,value,JS_PROP_C_W_E)>=0;
}

static JSValue compile_module(JSContext *ctx,const char *source,size_t length,const char *name,bool main)
{
    JSValue compiled=JS_Eval(ctx,source,length,name,JS_EVAL_TYPE_MODULE|JS_EVAL_FLAG_COMPILE_ONLY);
    if (JS_IsException(compiled)) return compiled;
    JSValue meta=JS_GetImportMeta(ctx,JS_VALUE_GET_PTR(compiled));
    if (JS_IsException(meta)) goto failed;
    char *url=module_url(name);
    char *filename=js_strdup(ctx,name);
    if (!url || !filename) JS_ThrowOutOfMemory(ctx);
    const char *slash=strrchr(name,'/');
    size_t dir=slash ? (size_t)(slash-name) : 0;
    if (slash && (dir==0 || name[dir-1]==':')) ++dir;
#ifdef _WIN32
    if (filename) for (char *p=filename;*p;++p) if (*p=='/') *p='\\';
#endif
    bool ok=url && filename &&
        meta_property(ctx,meta,"url",JS_NewString(ctx,url)) &&
        meta_property(ctx,meta,"filename",JS_NewString(ctx,filename)) &&
        meta_property(ctx,meta,"dirname",JS_NewStringLen(ctx,filename,dir)) &&
        meta_property(ctx,meta,"main",JS_NewBool(ctx,main));
    free(url);
    js_free(ctx,filename);
    JS_FreeValue(ctx,meta);
    if (ok) return compiled;
failed:
    JS_FreeValue(ctx,compiled);
    return JS_EXCEPTION;
}

JSValue script_evaluate_module(JSContext *ctx,const char *source,size_t length,const char *name)
{
    JSValue compiled=compile_module(ctx,source,length,name,true);
    return JS_IsException(compiled) ? compiled : JS_EvalFunction(ctx,compiled);
}

static JSModuleDef *load_module(JSContext *ctx, const char *name, void *opaque)
{
    (void)opaque;
    size_t length;
    char *source = script_source(name, &length);
    if (!source) {
        JS_ThrowReferenceError(ctx, "cannot read module %s (maximum 1 MiB)", name);
        return NULL;
    }
    JSValue compiled = compile_module(ctx,source,length,name,false);
    free(source);
    if (JS_IsException(compiled)) return NULL;
    JSModuleDef *module = JS_VALUE_GET_PTR(compiled);
    JS_FreeValue(ctx, compiled);
    return module;
}

void script_enable_imports(JSRuntime *rt)
{
    JS_SetModuleLoaderFunc(rt, normalize, load_module, NULL);
}
