#pragma once
#include "launch.h"

enum notice_template { NOTICE_SHOW_CMD, NOTICE_ACTION_ARG, NOTICE_CLOSE_CMD };
typedef struct {
    uint32_t id;
    bool has_id;
    char tail[128];
    size_t used;
} notice_reply;

typedef struct {
    notice_reply reply;
    bool active;
#ifdef _WIN32
    void *process,*reader;
#else
    int process,reader;
#endif
} notice_helper;

const char *notice_sound(const char *name);
bool notice_same_backend(const startup_config *before,const startup_config *after);
bool notice_start(notice_helper *h,const startup_config *cfg,const termole_notification *m,
                  const char *window,const char *icon,uint32_t replace);
void notice_stop(notice_helper *h,bell_state *children,const startup_config *cfg,bool close_remote);
/* -2 is failure or completion without a persistent notification ID. */
int notice_poll(notice_helper *h,unsigned buttons);

/* -1 means no action, 0 is the default action, other buttons are one-based. */
int notice_feed(notice_reply *reply,const char *data,size_t length,bool done,unsigned buttons);
bool notice_validate(const char *pattern,enum notice_template kind);
bool notice_expand(launch_command *out,const startup_config *cfg,const termole_notification *message,
                   const char *window,const char *icon,uint32_t id,bool closing);
