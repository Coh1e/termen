#pragma once
static const struct { const char *delimiters,*word; } word_cases[]={
    {NULL,"dir/name.txt"},{"[]/。","name.txt"},{"[]/.","name"},{"","[dir/name.txt]"}
};
#define WORD_SAMPLE "x\u2003[dir/name.txt]\u2003y"
#define WORD_TOKEN "[dir/name.txt]"
