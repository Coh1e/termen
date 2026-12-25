#pragma once
#include <termole/termole.h>
#include <windows.h>

#define TERMOLE_VIEW_OUTPUT (WM_APP + 0x221)
enum view_notification { VIEW_ATTACH, VIEW_PAINT, VIEW_DETACH };
#ifdef __cplusplus
extern "C" {
#endif
void termole_view_notify(termole_session *session, HWND window, enum view_notification action);
#ifdef __cplusplus
}
#endif
