#pragma once
#include <termole/tui.h>

#include "gui/confirmation_kind.h"

static inline const char *confirmation_name(enum confirmation_kind kind)
{
    static const char *const names[]={"paste","url","launcher","command","clipboard","primary"};
    return (unsigned)kind<CONFIRM_COUNT ? names[kind] : NULL;
}

typedef struct {
    enum confirmation_kind kind;
    const char *detail;
    size_t size;
} confirmation_request;

/* The caller supplies a separate VT for the dialog. NULL means no code ran
 * and the native prompt can take over. Once started, only exit(0) grants. */
tui_program *confirmation_open(const tui_char *path,termole_vt *vt,int columns,int rows,
                               const confirmation_request *request);
