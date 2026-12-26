#pragma once
#include "config.h"

typedef struct {
    uint64_t next, flash_until;
} bell_state;

enum bell_effect {
    BELL_SOUND=1, BELL_URGENT=2, BELL_REDRAW=4
};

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
    if (!cfg->disable_bell_system) effects|=BELL_SOUND;
    if (cfg->bell_urgent && !focused) effects|=BELL_URGENT;
    if (cfg->bell_visual && (config_flash(cfg)>>24)) {
        state->flash_until=now+150;
        effects|=BELL_REDRAW;
    }
    return effects;
}
