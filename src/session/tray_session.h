#pragma once
#include "core/notice_icon.h"
#include <termole/termole.h>
#include "core/tray_queue.h"

#ifdef __cplusplus
extern "C" {
#endif
/* The Win32 tray owns OSC 99 control replies from the first child write. */
termole_status termole_create_tray_session(const termole_session_options *options,
                                           termole_session **out, int login_shell);
notice_icon *session_notice_icon(termole_session *,unsigned);
void termole_dispatch_tray(termole_session *session, tray_dispatch dispatch, void *context);
#ifdef __cplusplus
}
void termole_vt_use_tray(termole_vt *vt, termole::TrayQueue *queue);
#endif
