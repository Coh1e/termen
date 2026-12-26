#define _POSIX_C_SOURCE 200809L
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
#include <stdio.h>
#include <unistd.h>

const char *script_replace_file(const char *path,const char *bytes,size_t size)
{
    const char *slash=strrchr(path,'/');
    if (!slash || !slash[1]) return "InvalidFilePath";
    size_t dir=(size_t)(slash+1-path);
    const char suffix[]=".termole-XXXXXX";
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
