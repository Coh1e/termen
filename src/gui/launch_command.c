#include "gui/launch_command.h"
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
#ifdef _WIN32
    const char *program=cmd->argv[0];
    for (const char *p=program;*p;++p)
        if (*p=='/' || *p=='\\') program=p+1;
    bool shell=!_stricmp(program,"cmd.exe") || !_stricmp(program,"cmd");
#endif
    for (size_t i=0;i<argc;++i) {
        if (i) *end++=' ';
#ifdef _WIN32
        /* cmd.exe interprets quoted switches and built-in names differently. */
        const char *arg=cmd->argv[i];
        if (shell && i && *arg && strspn(arg,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/_-.")==strlen(arg)) {
            size_t n=strlen(arg);
            memcpy(end,arg,n);
            end+=n;
            continue;
        }
#endif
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
