#include "plugins.h"
#include "script/plugin.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static bool unc(const wchar_t *s)
{
    return wcsspn(s,L"\\/")>=2;
}

bool plugin_path(const wchar_t *config,const char *name,wchar_t *out,size_t capacity)
{
    wchar_t file[4096],base[4096],*leaf=NULL;
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name,-1,file,4096);
    if (n<=4 || wcscmp(file+n-4,L".js") || unc(file) || unc(config)) return false;
    DWORD len=GetFullPathNameW(config,4096,base,&leaf);
    if (!len || len>=4096 || !leaf || unc(base)) return false;
    if (file[1]==L':') {
        if (file[2]!=L'\\' && file[2]!=L'/') return false;
        leaf=base;
    } else if (*file==L'/' || *file==L'\\') leaf=base+2;
    if ((size_t)(leaf-base)+n>4096) return false;
    wcscpy(leaf,file);
    len=GetFullPathNameW(base,(DWORD)capacity,out,&leaf);
    if (!len || len>=capacity || !leaf || wcslen(leaf)<=3 || unc(out) ||
        out[1]!=L':' || wcschr(out+2,L':')) return false;
    wchar_t root[]={out[0],L':',L'\\',0};
    UINT drive=GetDriveTypeW(root);
    return drive==DRIVE_FIXED || drive==DRIVE_REMOVABLE || drive==DRIVE_RAMDISK || drive==DRIVE_CDROM;
}

void plugins_add(selection_plugins *plugins,const wchar_t *path)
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
    if (ok && WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,path,-1,name,sizeof name,NULL,NULL) &&
        termole_plugin_load(name,source,n,&plugin,&error)==TERMOLE_STATUS_OK) {
        termole_script **items=realloc(plugins->items,(plugins->count+1)*sizeof *items);
        if (items) {
            plugins->items=items;
            items[plugins->count++]=plugin;
        } else {
            termole_script_destroy(plugin);
            fprintf(stderr,"termole: insufficient memory for plugin\n");
        }
    } else fprintf(stderr,"termole: plugin %ls: %s\n",path,error ? error : "cannot load local script (maximum 1 MiB)");
    termole_free(error);
    free(source);
}

void plugins_close(selection_plugins *plugins)
{
    for (unsigned i=0;i<plugins->count;++i) termole_script_destroy(plugins->items[i]);
    free(plugins->items);
    *plugins=(selection_plugins){0};
}
