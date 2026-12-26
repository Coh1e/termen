#pragma once
#include <stdbool.h>
#include <termole/core.h>

#ifdef __cplusplus
extern "C" {
#endif
/* Private desktop channel. An empty update restores the configured ID.
   Never resize the public shell event batch for desktop-only metadata. */
enum { TERMOLE_APP_ID_BYTES = 385 };
bool termole_valid_app_id(const char *id, size_t bytes);
bool termole_vt_take_app_id(termole_vt *vt, char id[TERMOLE_APP_ID_BYTES]);
#ifdef _WIN32
struct termole_session;
bool termole_session_take_app_id(struct termole_session *session, char id[TERMOLE_APP_ID_BYTES]);
#endif
#ifdef __cplusplus
}
#endif
