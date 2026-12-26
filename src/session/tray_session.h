#pragma once
#include <termole/termole.h>

#ifdef __cplusplus
extern "C" {
#endif
/* The Win32 tray owns OSC 99 control replies from the first child write. */
termole_status termole_create_tray_session(const termole_session_options *options,
                                           termole_session **out);
void termole_vt_use_tray(termole_vt *vt);
#ifdef __cplusplus
}
#endif
