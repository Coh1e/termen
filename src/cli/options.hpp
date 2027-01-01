#pragma once
#include "parser.h"
#include <initializer_list>

namespace termole::cli {
enum Context : unsigned {
    window=1, client=2, server=4, list=8, info=16, entry=32, any=63
};
enum class Form { flag, separate, value, level, color, stop, script };

struct Option {
    option_id id;
    unsigned contexts;
    Form form;
    std::initializer_list<std::string_view> names;
};

inline constexpr Option options[]{
    {OPT_DIRECTORY,window|client,Form::value,{"-D","--working-directory","--cwd"}},
    {OPT_TERM,window|client,Form::value,{"-t","--term"}},
    {OPT_LOGIN,window|client,Form::flag,{"-L","--login-shell"}},
    {OPT_ENV,window|client,Form::separate,{"--env"}},
    {OPT_HOLD,window|client,Form::flag,{"-H","--hold"}},
    {OPT_EXECUTE,window|client,Form::stop,{"-e","--"}},
    {OPT_LUA,window|client,Form::script,{"--lua"}},
    {OPT_ALLOW_FFI,window,Form::flag,{"--allow-ffi"}},
    {OPT_APP,window|client,Form::script,{"--app"}},
    {OPT_GUI,window,Form::flag,{"--gui"}},
    {OPT_CLOSE,window,Form::flag,{"--close-on-exit"}},
    {OPT_TITLE,window|client,Form::separate,{"-T","--title"}},
    {OPT_IDENTITY,window|client,Form::value,{"-a","--app-id","--class"}},
    {OPT_CELLS,window|client,Form::value,{"-W","--window-size-chars"}},
    {OPT_PIXELS,window|client,Form::value,{"-w","--window-size-pixels"}},
    {OPT_MAX,window|client,Form::flag,{"-m","--maximized"}},
    {OPT_FULL,window|client,Form::flag,{"-F","--fullscreen"}},
    {OPT_BORDER,window|client,Form::flag,{"--borderless"}},
#ifdef _WIN32
    {OPT_ICON,window,Form::value,{"--icon"}},
    {OPT_CENTER,window,Form::flag,{"--center"}},
    {OPT_X,window,Form::value,{"--x"}},
    {OPT_Y,window,Form::value,{"--y"}},
    {OPT_COLUMNS,window,Form::separate,{"--columns"}},
    {OPT_ROWS,window,Form::separate,{"--rows"}},
    {OPT_OPACITY,window,Form::separate,{"--opacity"}},
    {OPT_NO_CONFIG,window,Form::flag,{"--no-config"}},
#endif
    {OPT_CHECK,window,Form::flag,{"-C","--check-config"}},
    {OPT_CONFIG,window|client,Form::value,{"-c","--config"}},
    {OPT_OVERRIDE,window|client,Form::value,{"-o","--override"}},
    {OPT_LEVEL,window|client,Form::level,{"-d","--log-level"}},
    {OPT_COLOR,window|client,Form::color,{"-l","--log-colorize"}},
    {OPT_PIPE,window|client,Form::flag,{"--pipe"}},
    {OPT_STDERR,window|client,Form::flag,{"--stderr"}},
    {OPT_SERVER,server,Form::flag,{"-s","--server"}},
    {OPT_PID,server,Form::value,{"-p","--print-pid"}},
#ifndef __APPLE__
    {OPT_CLIENT,entry,Form::separate,{"--client"}},
#endif
    {OPT_DETACH,client,Form::flag,{"-N","--no-wait"}},
    {OPT_FORWARD,client,Form::flag,{"-E","--client-environment"}},
    {OPT_SHARE,window,Form::flag,{"--share"}},
    {OPT_HOST,list|info,Form::separate,{"--server"}},
    {OPT_ID,info,Form::separate,{"--id"}},
    {OPT_CURRENT,info,Form::flag,{"--current"}},
    {OPT_LICENSES,window,Form::flag,{"--licenses"}},
    {OPT_VERSION,window,Form::flag,{"--version"}},
    {OPT_HELP,any,Form::flag,{"--help"}},
};

// Reusing a name in disjoint modes (e.g. --server) is intentional.
static_assert([] {
    bool seen[OPT_COUNT]{};
    for (const auto& opt:options) {
        if (seen[opt.id] || !opt.contexts || !opt.names.size()) return false;
        seen[opt.id]=true;
        for (const auto& name:opt.names) {
            if (!name.starts_with('-') || name.size()<2) return false;
            for (const auto& other:options) {
                if (!(other.contexts & opt.contexts)) continue;
                for (const auto& alias:other.names)
                    if (&alias!=&name && alias==name) return false;
            }
        }
    }
    return true;
}());
}
