#pragma once
typedef enum {
    OPT_NONE,
    OPT_DIRECTORY,
    OPT_TERM,
    OPT_LOGIN,
    OPT_ENV,
    OPT_HOLD,
    OPT_EXECUTE,
    OPT_GUI,
    OPT_CLOSE,
    OPT_TITLE,
    OPT_IDENTITY,
    OPT_CELLS,
    OPT_PIXELS,
    OPT_MAX,
    OPT_FULL,
    OPT_BORDER,
    OPT_ICON,
    OPT_CENTER,
    OPT_X,
    OPT_Y,
    OPT_COLUMNS,
    OPT_ROWS,
    OPT_OPACITY,
    OPT_NO_CONFIG,
    OPT_CHECK,
    OPT_CONFIG,
    OPT_OVERRIDE,
    OPT_LEVEL,
    OPT_COLOR,
    OPT_PIPE,
    OPT_STDERR,
    OPT_SERVER,
    OPT_PID,
    OPT_CLIENT,
    OPT_DETACH,
    OPT_FORWARD,
    OPT_SHARE,
    OPT_HOST,
    OPT_ID,
    OPT_CURRENT,
    OPT_LICENSES,
    OPT_VERSION,
    OPT_HELP,
    OPT_LUA,
    OPT_APP,
    OPT_ALLOW_FFI,
    OPT_COUNT
} option_id;
#include "cli/usage.h"
#include "common/diagnostic.h"
#include <stdbool.h>
#include <stdint.h>

// Window settings and CLI options accept the same numeric limits.
static const struct { option_id id; cli_range range; } window_numbers[]={
    {OPT_COLUMNS,{"columns",1,1000}},
    {OPT_ROWS,{"rows",1,1000}},
    {OPT_OPACITY,{"opacity",10,100}}
};

static inline const cli_range *window_range(option_id id)
{
    for (size_t i=0;i<sizeof window_numbers/sizeof *window_numbers;i++)
        if (window_numbers[i].id==id)
            return &window_numbers[i].range;
    return NULL;
}

typedef enum {
    MODE_WINDOW, MODE_CLIENT, MODE_SERVER, MODE_RELOAD,
    MODE_CLI, MODE_LIST, MODE_INFO, MODE_LUA, MODE_CHECK, MODE_GUI
} cli_mode;

typedef enum { CLOSE_ON_EXIT, KEEP_FAILED, HOLD_OUTPUT } exit_policy;
typedef enum { COLOR_AUTO, COLOR_ALWAYS, COLOR_NEVER } cli_color;


// cli_parse owns retained values until cli_release. Hosted windows borrow
// the receiver’s request for the duration of the synchronous callback.
typedef struct cli_request {
    cli_mode mode;
    option_id action;
    uint32_t pid;
    size_t first, client_index;
    const native_char *path, *directory, *title, *app_id, *application, *grid;
    const native_char *pid_target, *session_id;
    bool current, grid_pixels, login, gui, borderless, share, named_app, allow_ffi;
    exit_policy retention;
    option_id window_mode;
    app_log_level level;
    cli_color color;
    size_t term_size;
#ifdef _WIN32
    const native_char *icon;
    int x, y, cols, rows, opacity;
    bool has_x, has_y, center, no_config;
#endif
    bool pipe_io, pipe_error, detach, forward, external_pipe;
    const native_char *const *environment;
    const native_char *const *overrides;
    size_t environment_count, override_count;
    cli_error error;
    bool valid;
} cli_request;

#ifdef __cplusplus
extern "C" {
#endif
const cli_request *cli_parse(int argc, const native_char *const *argv);
void cli_release(const cli_request *request);
#ifdef __cplusplus
}
#include <deque>
#include <span>
#include <vector>

namespace termole::cli {
enum class Origin { command, client, local_client };
using Arguments = std::span<const native_char *const>;

// C and C++ consume the same fields. Addresses in the view stay stable
// through configuration reloads, so this owner cannot be copied or moved.
class Request final : public cli_request {
    struct Parser;
public:
    struct ForwardArg {
        size_t index, offset;
        const native_char *path; // Null selects automatic log color.
    };
private:
    std::vector<ForwardArg> forwarding;
    // Appending options must not invalidate strings already exposed via the C view.
    std::deque<NativeText> values;
    std::vector<const native_char*> env,changes;
    NativeText term;
public:
    std::span<const ForwardArg> forwarded_args() const { return forwarding; }
    explicit Request(Arguments argv,Origin origin=Origin::command);
    Request(const Request&)=delete;
    Request& operator=(const Request&)=delete;
};
}
#endif
