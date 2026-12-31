#define _XOPEN_SOURCE 700
#include "module_url.h"
#include "script_files.h"
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>

// Count UTF-16 code units, including any prefix needed by the Win32 API.
wchar_t *script_extended_path(const wchar_t *path)
{
    size_t n=wcslen(path);
    if (n>=32767) return NULL;
    if (n<MAX_PATH || !wcsncmp(path,L"\\\\?\\",4) || !wcsncmp(path,L"\\\\.\\",4))
        return _wcsdup(path);
    int unc=!wcsncmp(path,L"\\\\",2);
    const wchar_t *prefix=unc ? L"\\\\?\\UNC\\" : L"\\\\?\\";
    size_t count=wcslen(prefix);
    if (unc) { path+=2; n-=2; }
    if (count+n>=32767) return NULL;
    wchar_t *result=malloc((count+n+1)*sizeof *result);
    if (result) {
        wmemcpy(result,prefix,count);
        wmemcpy(result+count,path,n+1);
    }
    return result;
}

static const char *replace_windows(const wchar_t *name,const char *bytes,size_t size)
{
    const wchar_t *slash=wcsrchr(name,L'\\');
    if (!slash || !slash[1]) return "InvalidFilePath";
    size_t dir=(size_t)(slash+1-name);
    unsigned char nonce[16];
    if (BCryptGenRandom(NULL,nonce,sizeof nonce,BCRYPT_USE_SYSTEM_PREFERRED_RNG)!=0)
        return "TempFileCreateFailed";
    wchar_t *temp=malloc((dir+33)*sizeof *temp);
    if (!temp) return "OutOfMemory";
    wmemcpy(temp,name,dir);
    const wchar_t *hex=L"0123456789abcdef";
    for (size_t i=0;i<sizeof nonce;++i) {
        temp[dir+i*2]=hex[nonce[i]>>4];
        temp[dir+i*2+1]=hex[nonce[i]&15];
    }
    temp[dir+32]=0;
    wchar_t *from=script_extended_path(temp),*to=script_extended_path(name);
    free(temp);
    const char *error=NULL;
    if (!from || !to) error="NameTooLong";
    else {
        HANDLE file=CreateFileW(from,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
        if (file==INVALID_HANDLE_VALUE) error="TempFileCreateFailed";
        else {
            while (size) {
                DWORD written=0;
                if (!WriteFile(file,bytes,(DWORD)size,&written,NULL) || !written) {
                    error="FileWriteFailed";
                    break;
                }
                bytes+=written;
                size-=written;
            }
            if (!CloseHandle(file)) error="FileWriteFailed";
            if (!error && !MoveFileExW(from,to,MOVEFILE_REPLACE_EXISTING)) error="FileReplaceFailed";
            if (error) DeleteFileW(from);
        }
    }
    free(from);
    free(to);
    return error;
}

const char *script_replace_file(const char *path,const char *bytes,size_t size)
{
    int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path,-1,NULL,0);
    if (!count || count>32767) return "InvalidFilePath";
    wchar_t *wide=malloc(count*sizeof *wide);
    if (!wide) return "OutOfMemory";
    if (!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path,-1,wide,count)) {
        free(wide);
        return "InvalidFilePath";
    }
    for (wchar_t *p=wide;*p;++p) if (*p=='/') *p='\\';
    wchar_t *full=_wfullpath(NULL,wide,32768);
    free(wide);
    if (!full) return "InvalidFilePath";
    const char *error=replace_windows(full,bytes,size);
    free(full);
    return error;
}
#else
#include <errno.h>
#include <unistd.h>

const char *script_replace_file(const char *path,const char *bytes,size_t size)
{
    const char *slash=strrchr(path,'/');
    if (!slash || !slash[1]) return "InvalidFilePath";
    size_t dir=(size_t)(slash+1-path);
    const char suffix[]=".termen-XXXXXX";
    char *temp=malloc(dir+sizeof suffix);
    if (!temp) return "OutOfMemory";
    memcpy(temp,path,dir);
    memcpy(temp+dir,suffix,sizeof suffix);
    int fd=mkstemp(temp);
    const char *error=NULL;
    if (fd<0) error="TempFileCreateFailed";
    else {
        while (size) {
            ssize_t n=write(fd,bytes,size);
            if (n<0 && errno==EINTR) continue;
            if (n<=0) { error="FileWriteFailed"; break; }
            bytes+=n;
            size-=(size_t)n;
        }
        if (close(fd)) error="FileWriteFailed";
        if (!error && rename(temp,path)) error="FileReplaceFailed";
        if (error) unlink(temp);
    }
    free(temp);
    return error;
}
#endif

#ifdef _WIN32
wchar_t *script_wide_path(const char *name)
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
#ifdef _WIN32
char *script_path(const wchar_t *path)
#else
char *script_path(const char *path)
#endif
{
#ifdef _WIN32
    wchar_t *full=_wfullpath(NULL,path,32768);
    if (!full) return NULL;
    wchar_t *absolute=script_extended_path(full);
    free(full);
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

FILE *script_open_source(const char *name)
{
#ifdef _WIN32
    wchar_t *path = script_wide_path(name);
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
    FILE *file=script_open_source(name);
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
