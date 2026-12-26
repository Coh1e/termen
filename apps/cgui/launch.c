#include "launch.h"
#include "terminal_spawn.h"
#include "core/unicode.h"
#include <stdlib.h>
#include <string.h>

void launch_free(launch_command *cmd)
{
    free(cmd->storage);
    free(cmd->argv);
    free(cmd->line);
    *cmd=(launch_command){0};
}

static bool space(char ch) { return ch==' ' || ch=='\t'; }

/* Split the configured Windows-style command before inserting untrusted text. */
static const char *argument(const char *p,char **dest)
{
    bool quoted=false;
    char *out=*dest;
    while (*p && (quoted || !space(*p))) {
        size_t slashes=0;
        while (*p=='\\') { ++slashes; ++p; }
        if (*p=='"') {
            memset(out,'\\',slashes/2);
            out+=slashes/2;
            ++p;
            if (slashes%2) *out++='"';
            else if (quoted && *p=='"') { *out++='"'; ++p; }
            else quoted=!quoted;
        } else {
            memset(out,'\\',slashes);
            out+=slashes;
            if (*p && (quoted || !space(*p))) *out++=*p++;
        }
    }
    *out++=0;
    *dest=out;
    return quoted ? NULL : p;
}

static char *quote_arg(char *out,const char *arg)
{
    *out++='"';
    while (*arg) {
        size_t slashes=0;
        while (*arg=='\\') { ++arg; ++slashes; }
        if (!*arg || *arg=='"') slashes*=2;
        if (*arg=='"') ++slashes;
        memset(out,'\\',slashes);
        out+=slashes;
        if (*arg) *out++=*arg++;
    }
    *out++='"';
    return out;
}

bool launch_split(launch_command *cmd,const char *pattern)
{
    *cmd=(launch_command){0};
    size_t len=strlen(pattern),argc=0;
    if (!len || len>32767*3 || strpbrk(pattern,"\r\n")) return false;
    cmd->storage=malloc(len+1);
    cmd->argv=calloc(len+2,sizeof *cmd->argv);
    if (!cmd->storage || !cmd->argv) goto fail;
    char *next=cmd->storage;
    for (const char *p=pattern;*p;) {
        while (space(*p)) ++p;
        if (!*p) break;
        char *arg=next;
        p=argument(p,&next);
        if (!p) goto fail;
        cmd->argv[argc++]=arg;
    }
    if (argc) return true;
fail:
    launch_free(cmd);
    return false;
}

bool launch_expand(launch_command *cmd,const char *pattern,const char *token,const char *value)
{
    if (!launch_split(cmd,pattern)) return false;
    bool used=false;
    for (size_t i=0;cmd->argv[i];++i) {
        char *arg=cmd->argv[i];
        if (i && !strcmp(arg,token)) {
            cmd->argv[i]=(char *)value;
            used=true;
        } else if (strstr(arg,token)) {
            launch_free(cmd);
            return false;
        }
    }
    if (used) return launch_finish(cmd);
    launch_free(cmd);
    return false;
}

bool launch_finish(launch_command *cmd)
{
    size_t argc=0,capacity=1;
    if (!cmd->argv[0] || !*cmd->argv[0] || strchr(cmd->argv[0],'"')) goto fail;
    while (cmd->argv[argc]) {
        size_t len=strlen(cmd->argv[argc++]);
        if (len>32767*3) goto fail;
        capacity+=3+2*len;
        if (capacity>2*32767*3+1) goto fail;
    }
    cmd->line=malloc(capacity);
    if (!cmd->line) goto fail;
    char *end=cmd->line;
    for (size_t i=0;i<argc;++i) {
        if (i) *end++=' ';
        end=quote_arg(end,cmd->argv[i]);
    }
    *end=0;
    const char *bytes=cmd->line;
    size_t left=(size_t)(end-bytes),units=0;
    termole_utf8_decoder decoder={0};
    uint32_t cp;
    while (termole_utf8_next(&decoder,&bytes,&left,&cp)) {
        units+=cp>0xffff ? 2 : 1;
        if (decoder.malformed || units>=32767) goto fail;
    }
    if (!decoder.remaining) return true;
fail:
    launch_free(cmd);
    return false;
}

bool launch_url(bell_state *children,const char *pattern,const char *url)
{
    launch_command cmd;
    if (!launch_expand(&cmd,pattern,"${url}",url)) return false;
#ifdef _WIN32
    (void)children;
    wchar_t *line=malloc(32767*sizeof *line);
    STARTUPINFOW si={.cb=sizeof si};
    PROCESS_INFORMATION pi={0};
    bool ok=line && MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,cmd.line,-1,line,32767) &&
        CreateProcessW(NULL,line,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,NULL,&si,&pi);
    if (ok) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    free(line);
#else
    bool ok=gui_spawn_process(children,cmd.argv[0],cmd.argv);
#endif
    launch_free(&cmd);
    return ok;
}
