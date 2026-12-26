#pragma once
#include <termole/shortcuts.h>
#include <stdbool.h>
#include <string.h>

/* The entire configuration is copied on reload and callback edits. Keep
 * offsets instead of pointers so a rejected edit cannot change live rules. */
typedef struct {
    uint16_t name,pattern,launch;
} regex_rule;

typedef struct {
    regex_rule entries[TERMOLE_PIPE_TARGETS];
    uint16_t count,used,url;
    char data[65536];
} regex_rules;

static inline const char *regex_value(const regex_rules *rules,uint16_t offset)
{
    return rules && offset ? rules->data+offset : NULL;
}

static inline const regex_rule *regex_bound_rule(const regex_rules *rules,unsigned action)
{
    unsigned index=termole_regex_index(action);
    if (!rules || !termole_regex_action(action) || index>=rules->count) return NULL;
    return rules->entries+index;
}

static inline bool regex_bound_valid(const regex_rules *rules,unsigned action)
{
    const regex_rule *r=regex_bound_rule(rules,action);
    return r && r->pattern && (!termole_regex_launch(action) || r->launch);
}

int rule_index(regex_rules *rules,const char *name,size_t size);
bool set_rule(regex_rules *rules,const char *name,const char *key,const char *value);
