#pragma once

#include <stddef.h>
#include <string.h>

/* Record sizes include the introducer and terminator. For osc and dcs,
   subtract four to obtain the parser's string length, including the selector.
   No queries, notifications, clipboard operations or printable link labels. */
typedef struct {
    const char *name;
    size_t bytes, records;
    const char *prefix, *suffix;
} escape_workload;

static const escape_workload escape_workloads[] = {
    {"ascii",   82, 10000, NULL, NULL},
    {"unicode",114, 10000, NULL, NULL},
    {"csi",    108, 10000, NULL, NULL},
    {"osc",   8029, 1024, "\033]99991;", "\033\\"},
    {"dcs",   8029, 1024, "\033P?999z", "\033\\"},
    {"osc8",  8029, 1024, "\033]8;;urn:termole:", "\033\\\033]8;;\033\\"}
};

static inline const escape_workload *escape_lookup(const char *name)
{
    for (size_t i=0;i<sizeof escape_workloads/sizeof escape_workloads[0];++i)
        if (!strcmp(name,escape_workloads[i].name)) return &escape_workloads[i];
    return NULL;
}

/* The three line workloads reproduce the original ConPTY writer byte for
   byte, independent of compiler source and execution character sets. */
static inline int escape_record(const escape_workload *mode,char *out,size_t bytes)
{
    if (mode->prefix) {
        size_t head=strlen(mode->prefix),tail=strlen(mode->suffix);
        if (bytes<=head+tail) return 0;
        memcpy(out,mode->prefix,head);
        for (size_t i=head;i<bytes-tail;++i) out[i]=(char)('a'+(i-head)%26);
        memcpy(out+bytes-tail,mode->suffix,tail);
        return 1;
    }
    if (bytes!=mode->bytes) return 0;
    if (!strcmp(mode->name,"ascii")) {
        memset(out,'x',76);
    } else if (!strcmp(mode->name,"unicode")) {
        static const char text[]="\xe7\xbb\x88\xe7\xab\xaf\xe6\xb5\x8b";
        for (int i=0;i<12;++i) memcpy(out+9*i,text,9);
    } else {
        for (int i=0;i<6;++i) {
            memcpy(out+17*i,"\033[31mABCDEFGHIJKL",17);
            out[17*i+3]=(char)('1'+i);
        }
    }
    memcpy(out+bytes-6,"\033[0m\r\n",6);
    return 1;
}
