#pragma once
#include "core/sixel.h"
#include "ipc/share.h"
#include "core/notice_icon.h"
#include <termole/termole.h>
#include "core/tray_queue.h"

#ifdef __cplusplus
extern "C" {
#endif
/* The Win32 tray owns OSC 99 control replies from the first child write. */
termole_status termole_create_tray_session(const termole_session_options *options,
                                           termole_session **out, int login_shell,vt_graphics_config graphics,
                                           const hosted_io *host, bool allow_focused);
void termole_tray_allow_focused_notifications(termole_session *session, bool allow);
void termole_tray_colors(termole_session *session,termole_color_defaults colors,vt_graphics_config graphics);
notice_icon *session_notice_icon(termole_session *,unsigned);
void termole_dispatch_tray(termole_session *session, tray_dispatch dispatch, void *context);
#ifdef __cplusplus
}
void termole_vt_use_tray(termole_vt *vt, termole::TrayQueue *queue);
#endif
