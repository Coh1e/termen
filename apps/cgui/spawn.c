#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "terminal_spawn.h"
#include "core/unicode.h"
#include <string.h>
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#define equal_prefix _strnicmp
#else
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#define equal_prefix strncasecmp
#endif

char *stream_command(const char *command,bool diagnostic,bool hosted)
{
    if (!command[strspn(command," \t")] || strlen(command)>32767*3) return NULL;
    char client[48]="";
#ifdef _WIN32
    wchar_t wide[32768];
    DWORD n=GetModuleFileNameW(NULL,wide,ARRAYSIZE(wide));
    if (!n || n>=ARRAYSIZE(wide)) return NULL;
    int bytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide,-1,NULL,0,NULL,NULL);
    char *exe=bytes ? malloc(bytes) : NULL;
    if (!exe || !WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide,-1,exe,bytes,NULL,NULL)) {
        free(exe);
        return NULL;
    }
    unsigned long pid=GetCurrentProcessId();
#else
#ifdef __APPLE__
    char exe[4096];
    uint32_t length=sizeof exe;
    if (_NSGetExecutablePath(exe,&length)) return NULL;
#else
    const char *exe="/proc/self/exe";
#endif
    unsigned long pid=(unsigned long)getpid();
#endif
    if (hosted) snprintf(client,sizeof client,"--client %lu ",pid);
    size_t cap=strlen(exe)+strlen(command)+96;
    char *line=malloc(cap);
    if (line) snprintf(line,cap,"\"%s\" %s--pipe %s-e %s",exe,client,diagnostic ? "--stderr " : "",command);
#ifdef _WIN32
    free(exe);
#endif
    return line;
}

static int hex_digit(unsigned char c)
{
    if (c>='0' && c<='9') return c-'0';
    if (c>='a' && c<='f') return c-'a'+10;
    if (c>='A' && c<='F') return c-'A'+10;
    return -1;
}

bool local_directory(const char *uri,const char *host,config_char *path,size_t capacity)
{
    if (!uri || !capacity || equal_prefix(uri,"file://",7)) return false;
    const char *authority=uri+7,*p=strchr(authority,'/');
    if (!p) return false;
    size_t len=(size_t)(p-authority);
    if (len && !(len==9 && !equal_prefix(authority,"localhost",9)) &&
        !(host && len==strlen(host) && !equal_prefix(authority,host,len))) return false;
#ifdef _WIN32
    ++p;
#endif
    char decoded[TERMOLE_DIRECTORY_URI_CAPACITY];
    size_t n=0;
    while (*p) {
        unsigned char c=(unsigned char)*p++;
        if (c=='?' || c=='#' || n+1>=sizeof decoded) return false;
        if (c=='%') {
            if (!p[0] || !p[1]) return false;
            int hi=hex_digit(p[0]),lo=hex_digit(p[1]);
            if (hi<0 || lo<0) return false;
            c=(unsigned char)(hi*16+lo);
            p+=2;
        }
        if (c<32 || c==127) return false;
#ifdef _WIN32
        if (c=='"' || (c==':' && n!=1)) return false;
        if (c=='/') c='\\';
#endif
        decoded[n++]=(char)c;
    }
    decoded[n]=0;
    termole_utf8_decoder state={0};
    const char *bytes=decoded;
    size_t left=n;
    uint32_t cp;
    while (left) {
        if (!termole_utf8_next(&state,&bytes,&left,&cp) || cp==0xfffd) return false;
    }
#ifdef _WIN32
    if (n<3 || decoded[1]!=':' || decoded[2]!='\\' ||
        !((decoded[0]>='A' && decoded[0]<='Z') || (decoded[0]>='a' && decoded[0]<='z'))) return false;
    return MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,decoded,-1,path,(int)capacity)>0;
#else
    if (!n || decoded[0]!='/' || decoded[1]=='/' || n>=capacity) return false;
    memcpy(path,decoded,n+1);
    return true;
#endif
}

#ifdef _WIN32
/* Path arguments cannot contain quotes. Double trailing slashes before the closing quote. */
static bool append_path(wchar_t *line,const wchar_t *flag,const wchar_t *path)
{
    if (!path) return true;
    size_t needed=wcslen(line)+wcslen(flag)+wcslen(path)+4;
    size_t slashes=0;
    for (const wchar_t *p=path;*p;++p) {
        if (*p==L'\\') { ++slashes; continue; }
        if (*p==L'"') needed+=slashes+1;
        slashes=0;
    }
    if (needed+slashes>=32768) return false;
    wcscat(line,L" ");
    wcscat(line,flag);
    wcscat(line,L" \"");
    wchar_t *out=line+wcslen(line);
    while (*path) {
        size_t n=0;
        while (*path==L'\\') { ++n; ++path; }
        if (!*path || *path==L'"') n=2*n+(*path!=0);
        while (n--) *out++=L'\\';
        if (*path) *out++=*path++;
    }
    *out=0;
    wcscat(line,L"\"");
    return true;
}
#endif

const config_char *receiver_directory(const startup_config *cfg,const char *uri,config_char path[4096])
{
    char host[256]={0};
#ifdef _WIN32
    DWORD length=sizeof host;
    if (!GetComputerNameA(host,&length)) host[0]=0;
    if (local_directory(uri,host,path,4096)) {
        DWORD attributes=GetFileAttributesW(path);
        if (attributes!=INVALID_FILE_ATTRIBUTES && (attributes&FILE_ATTRIBUTE_DIRECTORY)) return path;
    }
#else
    if (gethostname(host,sizeof host-1)) host[0]=0;
    struct stat st;
    if (local_directory(uri,host,path,4096) && !stat(path,&st) &&
        S_ISDIR(st.st_mode) && !access(path,X_OK)) return path;
#endif
    return cfg->has_directory ? cfg->directory : NULL;
}

bool spawn_terminal(bell_state *children,const startup_config *cfg,const char *uri,
                    const config_char *config,const config_char *script,const config_char *grid,bool grid_pixels,initial_window_mode mode,
                    bool (*hosted)(int,const config_char **),const char *command)
{
    config_char path[4096],shell[sizeof cfg->shell+6];
    if (command && *command) {
#ifdef _WIN32
        wcscpy(shell,L"shell=");
        if (!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,command,-1,shell+6,sizeof cfg->shell)) return false;
#else
        if (strlen(command)>=sizeof cfg->shell) return false;
        strcpy(shell,"shell=");
        strcat(shell,command);
#endif
    } else command=NULL;
    const config_char *directory=receiver_directory(cfg,uri,path);
    if (hosted) {
#ifdef _WIN32
#define OPT(s) L##s
#else
#define OPT(s) s
#endif
        const config_char **args=calloc(12+2*cfg->override_count,sizeof *args);
        if (!args) return false;
        int n=0;
        if (config) { args[n++]=OPT("--config"); args[n++]=config; }
        if (script) { args[n++]=OPT("--script"); args[n++]=script; }
        if (directory) { args[n++]=OPT("-D"); args[n++]=directory; }
        if (grid) { args[n++]=grid_pixels ? OPT("-w") : OPT("-W"); args[n++]=grid; }
        if (mode) args[n++]=mode==START_FULLSCREEN ? OPT("-F") : OPT("-m");
        for (size_t i=0;i<cfg->override_count;++i) {
            args[n++]=OPT("-o");
            args[n++]=cfg->overrides[i];
        }
        if (command) { args[n++]=OPT("-o"); args[n++]=shell; }
#undef OPT
        bool ok=hosted(n,args);
        free(args);
        return ok;
    }
#ifdef _WIN32
    (void)children;
    wchar_t exe[32768],line[32768]=L"termole.exe";
    DWORD n=GetModuleFileNameW(NULL,exe,ARRAYSIZE(exe));
    if (!n || n>=ARRAYSIZE(exe) || !append_path(line,L"--config",config) ||
        !append_path(line,L"--script",script) || !append_path(line,L"-D",directory) ||
        !append_path(line,grid_pixels ? L"-w" : L"-W",grid)) return false;
    for (size_t i=0;i<cfg->override_count;++i)
        if (!append_path(line,L"-o",cfg->overrides[i])) return false;
    if (command && !append_path(line,L"-o",shell)) return false;
    if (mode) {
        if (wcslen(line)+4>ARRAYSIZE(line)) return false;
        wcscat(line,mode==START_FULLSCREEN ? L" -F" : L" -m");
    }
    STARTUPINFOW startup={.cb=sizeof startup};
    PROCESS_INFORMATION child={0};
    if (!CreateProcessW(exe,line,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,NULL,&startup,&child)) return false;
    CloseHandle(child.hThread);
    CloseHandle(child.hProcess);
    return true;
#else
#ifdef __APPLE__
    char exe[4096];
    uint32_t length=sizeof exe;
    if (_NSGetExecutablePath(exe,&length)) return false;
#else
    const char *exe="/proc/self/exe";
#endif
    char **args=calloc(13+2*cfg->override_count,sizeof *args);
    if (!args) return false;
    args[0]="termole";
    int n=1;
    if (config) { args[n++]="--config"; args[n++]=(char *)config; }
    if (script) { args[n++]="--script"; args[n++]=(char *)script; }
    if (directory) { args[n++]="-D"; args[n++]=(char *)directory; }
    if (grid) { args[n++]=grid_pixels ? "-w" : "-W"; args[n++]=(char *)grid; }
    if (mode) args[n++]=mode==START_FULLSCREEN ? "-F" : "-m";
    for (size_t i=0;i<cfg->override_count;++i) {
        args[n++]="-o";
        args[n++]=(char *)cfg->overrides[i];
    }
    if (command) { args[n++]="-o"; args[n++]=shell; }
    args[n]=NULL;
    bool ok=gui_spawn_process(children,exe,args);
    free(args);
    return ok;
#endif
}
