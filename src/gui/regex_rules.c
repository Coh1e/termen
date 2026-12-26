#include "gui/regex_rules.h"
#include "gui/launch_command.h"
#include "core/regex.h"

static void slide_offset(uint16_t *offset,uint16_t removed,size_t bytes)
{
    if (*offset>removed) *offset-=(uint16_t)bytes;
}

static bool store(regex_rules *r,uint16_t *offset,const char *value,size_t n)
{
    size_t old=*offset ? strlen(r->data+*offset)+1 : 0;
    size_t used=r->used ? r->used : 1;
    if (!n || n>=UINT16_MAX-(used-old)) return false;
    if (old) {
        uint16_t removed=*offset;
        used-=old;
        memmove(r->data+removed,r->data+removed+old,used-removed);
        slide_offset(&r->url,removed,old);
        for (unsigned i=0;i<r->count;i++) {
            slide_offset(&r->entries[i].name,removed,old);
            slide_offset(&r->entries[i].pattern,removed,old);
            slide_offset(&r->entries[i].launch,removed,old);
        }
    }
    *offset=(uint16_t)used;
    memcpy(r->data+used,value,n);
    r->data[used+n]=0;
    r->used=(uint16_t)(used+n+1);
    return true;
}

int rule_index(regex_rules *r,const char *name,size_t n)
{
    if (!n || strcspn(name,".[] \t")<n) return -1;
    for (int i=0;i<r->count;i++) {
        const char *s=r->data+r->entries[i].name;
        if (strlen(s)==n && !memcmp(s,name,n)) return i;
    }
    if (r->count>=TERMOLE_PIPE_TARGETS || !store(r,&r->entries[r->count].name,name,n)) return -1;
    return r->count++;
}

bool set_rule(regex_rules *r,const char *name,const char *key,const char *value)
{
    bool launch=!strcmp(key,"launch");
    if (launch && name) {
        launch_command cmd;
        if (!launch_expand(&cmd,value,"${match}","test")) return false;
        launch_free(&cmd);
    } else if (!strcmp(key,"regex")) {
        termole_regex *compiled;
        if (regex_open(value,&compiled)!=REGEX_OK) return false;
        regex_close(compiled);
    } else return false;
    if (!name) return store(r,&r->url,value,strlen(value));
    uint16_t count=r->count,used=r->used;
    int index=rule_index(r,name,strlen(name));
    if (index<0) return false;
    regex_rule *rule=&r->entries[index];
    if (store(r,launch ? &rule->launch : &rule->pattern,value,strlen(value))) return true;
    if (count!=r->count) {
        *rule=(regex_rule){0};
        r->count=count;
        r->used=used;
    }
    return false;
}
