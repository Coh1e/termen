#include "core/unicode.h"
#include "grapheme_data.inc"

enum { PICTOGRAPH=16, INDIC_EXTEND=32, INDIC_LINKER=64, INDIC_CONSONANT=96 };

static unsigned properties(uint32_t cp)
{
    if (cp>=32 && cp<127) return GB_Other;
    if (cp>=0xac00 && cp<=0xd7a3) return (cp-0xac00)%28 ? GB_LVT : GB_LV;
    size_t lo=0,hi=sizeof grapheme_ranges/sizeof *grapheme_ranges;
    while (lo<hi) {
        size_t mid=lo+(hi-lo)/2;
        if (cp<grapheme_ranges[mid].first) hi=mid;
        else if (cp>grapheme_ranges[mid].last) lo=mid+1;
        else return grapheme_ranges[mid].flags;
    }
    return GB_Other;
}

static bool control(unsigned type)
{
    return type==GB_CR || type==GB_LF || type==GB_Control;
}

/* UAX #29 extended grapheme boundaries. Preserve just the relevant suffix
   of the input so arbitrarily long combining sequences remain linear. */
bool termole_grapheme_break(termole_grapheme *s,uint32_t cp)
{
    unsigned flags=properties(cp),now=flags&15,prev=s->previous,indic=flags&96;
    bool separate=true;
    if (!s->started) s->started=true;
    else if (prev==GB_CR && now==GB_LF) separate=false;
    else if (control(prev) || control(now)) separate=true;
    else if (prev==GB_L && (now==GB_L || now==GB_V || now==GB_LV || now==GB_LVT)) separate=false;
    else if ((prev==GB_LV || prev==GB_V) && (now==GB_V || now==GB_T)) separate=false;
    else if ((prev==GB_LVT || prev==GB_T) && now==GB_T) separate=false;
    else if (now==GB_Extend || now==GB_ZWJ || now==GB_SpacingMark || prev==GB_Prepend) separate=false;
    else if (s->linker && indic==INDIC_CONSONANT) separate=false;
    else if (s->joined_picture && (flags&PICTOGRAPH)) separate=false;
    else if (s->odd_region && now==GB_Regional_Indicator) separate=false;

    s->joined_picture=now==GB_ZWJ && s->picture;
    if (now!=GB_Extend) s->picture=(flags&PICTOGRAPH)!=0;
    if (indic!=INDIC_EXTEND) s->linker=indic==INDIC_LINKER;
    s->odd_region=now==GB_Regional_Indicator && !s->odd_region;
    s->previous=(uint8_t)now;
    return separate;
}
