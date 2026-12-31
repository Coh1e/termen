#define _POSIX_C_SOURCE 200809L
#include "ipc/share.h"
#include "cli/usage.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#include <unistd.h>
#endif

static share_identity current;

static void format_id(const share_identity *identity, char id[40])
{
    snprintf(id, 40, "%" PRIu32 "-%016" PRIx64 "-1", identity->pid, identity->instance);
}

bool share_prepare(bool enabled, bool pipe_io)
{
    char id[40] = {0};
    if (enabled) {
#ifdef _WIN32
        FILETIME creation, end, kernel, user;
        if (!GetProcessTimes(GetCurrentProcess(), &creation, &end, &kernel, &user)) return false;
        current.pid = GetCurrentProcessId();
        current.instance = ((uint64_t)creation.dwHighDateTime << 32) | creation.dwLowDateTime;
#else
        struct timespec now;
        if (clock_gettime(CLOCK_MONOTONIC, &now)) return false;
        current.pid = (uint32_t)getpid();
        current.instance = (uint64_t)now.tv_sec * 1000000000 + now.tv_nsec;
#endif
        current.pipe_io = pipe_io;
        format_id(&current, id);
    } else current = (share_identity){0};
    /* A nested unshared terminal must not inherit the outer session hint. */
#ifdef _WIN32
    return _putenv_s("TERMOLE_SESSION_ID", id) == 0;
#else
    return enabled ? !setenv("TERMOLE_SESSION_ID", id, 1) : !unsetenv("TERMOLE_SESSION_ID");
#endif
}

bool share_listen(void) { return !current.pid || metadata_start(current); }
void share_stop(void) { if (current.pid) metadata_stop(); }

static bool ascii_arg(const share_char *arg, char *dest, size_t capacity)
{
    size_t i = 0;
    for (; arg[i]; ++i) {
        if ((unsigned)arg[i] > 127 || i + 1 >= capacity) return false;
        dest[i] = (char)arg[i];
    }
    dest[i] = 0;
    return true;
}

static uint32_t parse_pid(const char *s, char delimiter)
{
    uint64_t value = 0;
    if (*s == '0') return 0;
    while (*s >= '0' && *s <= '9') {
        value = value * 10 + (*s++ - '0');
        if (value > UINT32_MAX) return 0;
    }
    return *s == delimiter ? (uint32_t)value : 0;
}

int share_query(bool list,uint32_t server,const share_char *session_id,bool use_current)
{
    char id[40]={0};
    const char *topic=list ? " cli list" : " cli info";
    if (session_id && (!ascii_arg(session_id,id,sizeof id) || !id[0]))
        return usage_error(topic,"invalid session ID",session_id);
    if (use_current) {
        if (server || id[0]) return usage_error(topic,"--current conflicts with --server or --id",NULL);
        const char *hint = getenv("TERMOLE_SESSION_ID");
        if (!hint || strlen(hint) >= sizeof(id)) return 1;
        strcpy(id, hint);
        server = parse_pid(id, '-');
    }
    if (!server) return usage_error(topic,"missing --server PID",NULL);
    if (!list && !id[0]) return usage_error(topic,"missing --id ID",NULL);
    share_identity found;
    if (list && server_list(server)) return 0;
    if (!metadata_query(server, &found)) {
        fputs("termen: shared host unavailable\n", stderr);
        return 1;
    }
    char live[40];
    format_id(&found, live);
    if (!list && strcmp(live, id)) {
        fputs("termen: stale or mismatched session\n", stderr);
        return 1;
    }
    printf("%s{\"id\":\"%s\",\"pipe\":%s}%s\n", list ? "[" : "", live,
           found.pipe_io ? "true" : "false", list ? "]" : "");
    return 0;
}
