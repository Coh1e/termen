#define _POSIX_C_SOURCE 200809L
#include "config.h"
#include "script_files.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#define ENTRY L"entry/init.js"
#else
#include <sys/stat.h>
#include <dirent.h>
#define ENTRY "entry/init.js"
#endif

#define CHECK(x) do { if (!(x)) {fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1;} } while(0)

#ifdef _WIN32
static int paths(void)
{
    wchar_t drive[261]=L"D:\\";
    wmemset(drive+3,L'x',257);
    wchar_t *s=script_extended_path(drive);
    CHECK(s && wcslen(s)==264);
    free(s);
    drive[259]=0;
    s=script_extended_path(drive);
    CHECK(s && wcslen(s)==259);
    free(s);
    wcscpy(drive+257,L"🦀");
    s=script_extended_path(drive);
    CHECK(s && wcslen(s)==259);
    free(s);
    wchar_t unc[320]=L"\\\\server\\share\\";
    wmemset(unc+wcslen(unc),L'x',257);
    s=script_extended_path(unc);
    CHECK(s && !wcsncmp(s,L"\\\\?\\UNC\\",8) && !wcscmp(s+8,unc+2));
    wchar_t *again=script_extended_path(s);
    CHECK(again && !wcscmp(s,again));
    free(again);
    free(s);
    static wchar_t huge[32764]=L"D:\\";
    wmemset(huge+3,L'x',32760);
    CHECK(!script_extended_path(huge));
    return 0;
}
#endif

int main(void)
{
#ifdef _WIN32
    CHECK(paths()==0);
    CHECK(SetEnvironmentVariableW(L"TERMOLE_FILE_FIXTURE",L"中=文"));
    wchar_t dir[32768],name[32768];
    DWORD n=GetFullPathNameW(L"entry",32000,dir,NULL);
    CHECK(n && n<32000);
    for (int i=0;i<13;++i) {
        wcscat(dir,L"\\long-plugin-directory");
        wchar_t *p=script_extended_path(dir);
        CHECK(p && (CreateDirectoryW(p,NULL) || GetLastError()==ERROR_ALREADY_EXISTS));
        free(p);
    }
    wcscpy(name,dir);
    wcscat(name,L"\\状态.txt");
    wchar_t *target=script_extended_path(name);
    CHECK(target);
    FILE *f=_wfopen(target,L"wb");
#else
    CHECK(setenv("TERMOLE_FILE_FIXTURE","中=文",1)==0);
    char dir[512]="entry",name[544];
    for (int i=0;i<13;++i) {
        strcat(dir,"/long-plugin-directory");
        mkdir(dir,0700);
    }
    snprintf(name,sizeof name,"%s/状态.txt",dir);
    FILE *f=fopen(name,"wb");
#endif
    CHECK(f && fputs("before",f)>=0 && fclose(f)==0);
#ifdef _WIN32
    HANDLE lock=CreateFileW(target,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    CHECK(lock!=INVALID_HANDLE_VALUE);
    free(target);
#endif
    static startup_config cfg,next;
    script_host *host=NULL;
    CHECK(config_read_text("",&cfg) && script_load(ENTRY,&cfg,&host));
#ifdef _WIN32
    CloseHandle(lock);
#endif
    script_bind(host,&cfg);
    script_io io={0};
    script_tick(host,&io);
    CHECK(script_take(host,&next)==SCRIPT_SETTINGS && !strcmp(next.title,"ok"));
    script_close(host);
#ifdef _WIN32
    wcscat(dir,L"\\*");
    wchar_t *pattern=script_extended_path(dir);
    WIN32_FIND_DATAW item;
    HANDLE search=FindFirstFileW(pattern,&item);
    free(pattern);
    CHECK(search!=INVALID_HANDLE_VALUE);
    do {
        CHECK(!wcscmp(item.cFileName,L".") || !wcscmp(item.cFileName,L"..") || !wcscmp(item.cFileName,L"状态.txt"));
    } while (FindNextFileW(search,&item));
    FindClose(search);
    f=_wfopen(L"entry/插件.bin",L"rb");
#else
    DIR *d=opendir(dir);
    CHECK(d);
    struct dirent *item;
    while ((item=readdir(d))) CHECK(!strcmp(item->d_name,".") || !strcmp(item->d_name,"..") || !strcmp(item->d_name,"状态.txt"));
    closedir(d);
    f=fopen("entry/插件.bin","rb");
#endif
    char data[8];
    CHECK(f && fread(data,1,sizeof data,f)==7 && !memcmp(data,"中\0文",7));
    fclose(f);
    return 0;
}
