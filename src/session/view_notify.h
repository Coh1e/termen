#pragma once
#include <termole/termole.h>
#include <windows.h>
#include "core/clipboard.h"
#include <stdbool.h>

#define TERMOLE_VIEW_OUTPUT (WM_APP + 0x221)
enum view_notification { VIEW_ATTACH, VIEW_PAINT, VIEW_DETACH };
#ifdef __cplusplus
extern "C" {
#endif
termole_status termole_retain_view_session(termole_session *source,termole_session **out);
void termole_release_view_session(termole_session *retained);
termole_status termole_view_status(termole_status status);
uint64_t termole_view_delay(termole_session *session,HWND window,bool configure,uint32_t lower,uint32_t upper);
void session_osc52_set(termole_session *,osc52_policy);
void session_osc52_take(termole_session *,osc52_batch *);
bool session_osc52_check(termole_session *,uint64_t,const char *,size_t);
void termole_view_notify(termole_session *session, HWND window, enum view_notification action);
#ifdef __cplusplus
}
#endif
