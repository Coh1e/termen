#pragma once
#include <termole/core.h>
#include <stdbool.h>

typedef enum { ALPHA_DEFAULT, ALPHA_MATCHING, ALPHA_ALL } alpha_mode;
typedef struct {
    float alpha;
    alpha_mode mode;
    bool specified,blur;
} background_effect;

static inline float background_opacity(background_effect effect,const termole_dynamic_colors *colors)
{
    if (colors && colors->has_alpha) return colors->background_alpha;
    return effect.specified ? effect.alpha : 1.0f;
}

static inline bool background_blur(background_effect effect,const termole_dynamic_colors *colors,bool effects_enabled)
{
    return effects_enabled && effect.blur && background_opacity(effect,colors)<1;
}
