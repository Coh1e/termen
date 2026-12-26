#include "notice_command.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

static int parse_line(notice_reply *r,unsigned buttons)
{
    size_t n=r->used;
    r->used=0;
    if (n>sizeof r->tail || memchr(r->tail,0,n)) return -1;
    char line[129];
    memcpy(line,r->tail,n);
    while (n && strchr(" \t\r",line[n-1])) --n;
    line[n]=0;
    const char *p=line+strspn(line," \t\r");
    bool action=!strncmp(p,"action=",7),explicit_id=!strncmp(p,"id=",3);
    p+=action ? 7 : explicit_id ? 3 : 0;
    if (!explicit_id && !strcmp(p,"default")) return 0;
    if (!*p) return -1;
    uint32_t value=0;
    while (*p) {
        unsigned digit=(unsigned)(*p++-'0');
        if (digit>9 || value>(UINT32_MAX-digit)/10) return -1;
        value=value*10+digit;
    }
    if (explicit_id || (!action && !r->has_id)) {
        r->has_id=true;
        r->id=value;
        return -1;
    }
    return value && value<=buttons ? (int)value : -1;
}

int notice_feed(notice_reply *r,const char *data,size_t length,bool done,unsigned buttons)
{
    for (size_t i=0;i<length;++i) {
        if (data[i]=='\n') {
            int result=parse_line(r,buttons);
            if (result>=0) return result;
        } else if (r->used<=sizeof r->tail) {
            if (r->used<sizeof r->tail) r->tail[r->used]=data[i];
            ++r->used;
        }
    }
    return done ? parse_line(r,buttons) : -1;
}

static const char *const keys[]={"app-id","window-title","title","body","category","urgency",
    "muted","sound-name","icon","expire-time","replace-id","action-name","action-label","id"};

static int key_index(enum notice_template kind,const char *key,size_t n)
{
    int first=kind==NOTICE_SHOW_CMD ? 0 : kind==NOTICE_ACTION_ARG ? 11 : 13;
    int last=kind==NOTICE_SHOW_CMD ? 11 : kind==NOTICE_ACTION_ARG ? 13 : 14;
    for (int i=first;i<last;++i)
        if (strlen(keys[i])==n && !memcmp(keys[i],key,n)) return i;
    return -1;
}

enum { bytes_limit=32767*3 };
typedef struct {
    launch_command *cmd;
    size_t used,argc,capacity;
    const char *values[14];
} expansion;

static bool append(expansion *e,const char *s,size_t n)
{
    if (!e) return true;
    if (n>bytes_limit-e->used) return false;
    memcpy(e->cmd->storage+e->used,s,n);
    e->used+=n;
    return true;
}

/* Scan only the trusted pattern. Values are copied verbatim, including dollar signs. */
static bool expand_arg(expansion *e,enum notice_template kind,const char *arg)
{
    if (e) {
        if (e->argc+1>=e->capacity) {
            size_t cap=e->capacity ? e->capacity*2 : 16;
            char **args=realloc(e->cmd->argv,cap*sizeof *args);
            if (!args) return false;
            e->capacity=cap;
            e->cmd->argv=args;
        }
        e->cmd->argv[e->argc++]=e->cmd->storage+e->used;
        e->cmd->argv[e->argc]=NULL;
    }
    const char *mark;
    while ((mark=strstr(arg,"${"))) {
        const char *end=strchr(mark+2,'}');
        if (!end || !append(e,arg,(size_t)(mark-arg))) return false;
        int i=key_index(kind,mark+2,(size_t)(end-mark-2));
        if (i<0 || (e && !append(e,e->values[i],strlen(e->values[i])))) return false;
        arg=end+1;
    }
    return append(e,arg,strlen(arg)+1);
}

static bool parse(launch_command *cmd,const char *pattern,enum notice_template kind)
{
    if (!launch_split(cmd,pattern)) return false;
    if (kind!=NOTICE_ACTION_ARG && (!*cmd->argv[0] || strchr(cmd->argv[0],'"') ||
        strstr(cmd->argv[0],"${"))) goto bad;
    for (size_t i=0;cmd->argv[i];++i) {
        if (kind==NOTICE_SHOW_CMD && !strcmp(cmd->argv[i],"${action-argument}")) continue;
        if (!expand_arg(NULL,kind,cmd->argv[i])) goto bad;
    }
    return true;
bad:
    launch_free(cmd);
    return false;
}

bool notice_validate(const char *pattern,enum notice_template kind)
{
    launch_command cmd;
    if (!parse(&cmd,pattern,kind)) return false;
    launch_free(&cmd);
    return true;
}

const char *notice_sound(const char *name)
{
    if (!strcmp(name,"silent") || !strcmp(name,"system")) return "";
    if (!strcmp(name,"error")) return "dialog-error";
    if (!strcmp(name,"warn") || !strcmp(name,"warning")) return "dialog-warning";
    if (!strcmp(name,"info")) return "dialog-information";
    if (!strcmp(name,"question")) return "dialog-question";
    return name;
}

bool notice_expand(launch_command *out,const startup_config *cfg,const termole_notification *m,
                   const char *window,const char *icon,uint32_t id,bool closing)
{
    *out=(launch_command){0};
    launch_command command={0},actions={0};
    enum notice_template kind=closing ? NOTICE_CLOSE_CMD : NOTICE_SHOW_CMD;
    if (!parse(&command,closing ? cfg->notice_close : cfg->notice_command,kind)) return false;
    bool ok=false;
    if (!closing && *cfg->notice_action && !parse(&actions,cfg->notice_action,NOTICE_ACTION_ARG)) goto done;
    out->storage=malloc(bytes_limit);
    if (!out->storage || m->button_count>8) goto done;
    char number[16],timeout[16],button[16];
    snprintf(number,sizeof number,"%u",(unsigned)id);
    snprintf(timeout,sizeof timeout,"%d",(int)m->timeout_ms);
    expansion e={.cmd=out,.values={
        *m->app_name ? m->app_name : *cfg->app_id ? cfg->app_id : "Termole",window,m->title,m->body,
        m->category,m->urgency==2 ? "critical" : m->urgency ? "normal" : "low",
        !*m->sound_name || !strcmp(m->sound_name,"silent") ? "true" : "false",
        notice_sound(m->sound_name),icon,timeout,number,NULL,NULL,number}};
    for (size_t i=0;command.argv[i];++i) {
        if (strcmp(command.argv[i],"${action-argument}")) {
            if (!expand_arg(&e,kind,command.argv[i])) goto done;
        } else if (actions.argv) {
            for (unsigned b=0;b<=m->button_count;++b) {
                snprintf(button,sizeof button,"%u",b);
                e.values[11]=b ? button : "default";
                e.values[12]=b ? m->labels+m->label_offsets[b-1] : "Activate";
                for (size_t j=0;actions.argv[j];++j)
                    if (!expand_arg(&e,NOTICE_ACTION_ARG,actions.argv[j])) goto done;
            }
        }
    }
    ok=launch_finish(out);
done:
    launch_free(&command);
    launch_free(&actions);
    if (!ok) launch_free(out);
    return ok;
}
