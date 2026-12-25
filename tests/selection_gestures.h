#pragma once
/* v0.2.9 window.zig exerciseMouseExtension, plus unmatched quote extension. */
#define GESTURE_FIRST "pre 'aa bb' last"
#define GESTURE_SECOND "next 'open"
#define GESTURE_BOTH GESTURE_FIRST "\n" GESTURE_SECOND

static const struct selection_gesture {
    int right, count, ctrl, x, y, end_x, end_y;
    const char *expected;
} gestures[] = {
    {0,3,0,6,0,6,0,"aa bb"},
    {1,1,0,13,0,13,0,"aa bb' last"},
    {1,1,1,13,0,13,0,"aa bb' la"},
    {1,1,0,12,0,12,0,"aa bb' l"},
    {0,3,0,6,0,1,0,"pre 'aa bb"},
    {0,4,0,6,0,6,0,GESTURE_FIRST},
    {1,1,0,3,1,3,1,GESTURE_BOTH},
    {0,3,0,7,1,7,1,GESTURE_SECOND},
    {1,1,0,2,0,2,0,GESTURE_BOTH},
    {0,4,0,7,1,2,0,GESTURE_BOTH},
    {0,1,1,0,0,2,1,"pre\nnex"},
    {1,1,1,6,1,6,1,"pre\nnex"},
    {1,1,0,1,1,1,1,"pr\nne"}
};
