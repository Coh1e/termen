#pragma once
#include "config.h"
#include "pipe_job.h"

typedef struct {
    uint64_t next, flash_until, next_command, next_notification;
    struct bell_child *children;
    pipe_job *pipes;
} bell_state;

enum bell_effect {
    BELL_SOUND=1, BELL_URGENT=2, BELL_REDRAW=4, BELL_COMMAND=8, BELL_NOTIFY=16
};

int bell_filter(bell_state *state,const startup_config *cfg,termole_shell_batch *batch,
                 unsigned effects,bool focused,bool visible,uint64_t now);
void bell_dispatch(bell_state *state,const startup_config *cfg,unsigned effects);
void bell_reap(bell_state *state);
void bell_close(bell_state *state);

static inline unsigned bell_update(bell_state *state,const startup_config *cfg,
                                   bool ring,bool focused,uint64_t now)
{
    unsigned effects=0;
    if (state->flash_until && now>=state->flash_until) {
        state->flash_until=0;
        effects|=BELL_REDRAW;
    }
    if (!ring || now<state->next) return effects;
    state->next=now+200;
    if (*cfg->bell_command && (!focused || cfg->bell_command_focused) && now>=state->next_command) {
        state->next_command=now+1000;
        effects|=BELL_COMMAND;
    }
    if (cfg->bell_notify) effects|=BELL_NOTIFY;
    if (!cfg->disable_bell_system) effects|=BELL_SOUND;
    if (cfg->bell_urgent && !focused) effects|=BELL_URGENT;
    if (cfg->bell_visual && (config_flash(cfg)>>24)) {
        state->flash_until=now+150;
        effects|=BELL_REDRAW;
    }
    return effects;
}

static inline unsigned alert_update(bell_state *state,const startup_config *cfg,
                                    const termole_shell_batch *batch,bool focused,uint64_t now)
{
    unsigned effects=0;
    if (batch->flash && (config_flash(cfg)>>24)) {
        state->flash_until=now+50;
        effects|=BELL_REDRAW;
    }
    return effects|bell_update(state,cfg,batch->ring,focused,now);
}
