#pragma once
#include <termole/core.h>

// Private session policy. RIS resets terminal state, not desktop preferences.
void vt_allow_focused_notifications(termole_vt *vt, bool allow);
