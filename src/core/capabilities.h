#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* NULL means unknown. An empty value denotes a boolean capability.
   Generated sequences borrow scratch until the next use of the buffer. */
const char *termole_capability(const char *name, char scratch[16]);

#ifdef __cplusplus
}
#endif
