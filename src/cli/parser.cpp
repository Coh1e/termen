#include "options.hpp"
#include <algorithm>
#include <array>
#include <cerrno>
#include <cwchar>
#include <utility>
#include <string_view>

namespace termole::cli {
namespace {
// Option names are ASCII. Compare without transcoding arbitrary POSIX bytes.
bool equals(NativeView value, std::string_view ascii)
{
    return std::ranges::equal(value, ascii);
}

struct Match {
    option_id id = OPT_NONE;
    Form form = Form::flag;
    const native_char *attached = nullptr;
};

Match lookup(NativeView token, unsigned context)
{
    for (const auto& [id,contexts,form,names]:options) {
        if (!(contexts & context)) continue;
        for (auto name:names) {
            if (!equals(token.substr(0,name.size()),name)) continue;
            const auto rest=token.substr(name.size());
            if (rest.empty()) return {id,form};
            const bool log=form==Form::level || form==Form::color;
            if (name.starts_with("--")) {
                if (rest.front()=='=' && (form==Form::value || log)) return {id,form,rest.data()+1};
            } else if (log) return {id,form,rest.data()};
        }
    }
    return {};
}

uint32_t positive_decimal(NativeView value, bool leading_zero)
{
    if (value.empty() || (!leading_zero && value.front()=='0')) return 0;
    uint32_t result = 0;
    for (const auto c : value) {
        if (c<'0' || c>'9' || result>(UINT32_MAX-(c-'0'))/10) return 0;
        result=result*10+(c-'0');
    }
    return result;
}


}

struct Request::Parser {
    Arguments args;
    Origin origin;
    Request& result;
    const native_char *last_term=nullptr;
    std::array<const native_char*,OPT_COUNT> seen{};
    unsigned context = window;
    size_t at = 1;

    void fail(const char *reason, const native_char *arg=nullptr,const cli_range *range=nullptr)
    {
        result.valid=false;
        result.error={reason,arg,range};
    }

    void start()
    {
        if (origin==Origin::client || origin==Origin::local_client) {
            context=client;
            result.mode=MODE_CLIENT;
            return;
        }
        if (args.size()<2) return;
        const NativeView first=args[1];
        if (equals(first,"reload")) {
            result.mode=MODE_RELOAD;
            if (args.size()>2 && lookup(args[2],entry).id==OPT_HELP) result.action=OPT_HELP;
            else if (args.size()<3) fail("missing PID");
            else if (args.size()>3) fail("unexpected argument",args[3]);
            else if (!(result.pid=positive_decimal(args[2],false))) fail("invalid PID",args[2]);
            at=args.size();
        } else if (equals(first,"cli")) {
            result.mode=MODE_CLI;
            if (args.size()<3) return fail("missing command");
            if (lookup(args[2],entry).id==OPT_HELP) result.action=OPT_HELP;
            else if (equals(args[2],"list")) { context=list; result.mode=MODE_LIST; }
            else if (equals(args[2],"info")) { context=info; result.mode=MODE_INFO; }
            else return fail("unknown command",args[2]);
            at=3;
        } else if (const auto option=lookup(first,server); option.id!=OPT_NONE && option.id!=OPT_HELP) {
            context=server;
            result.mode=MODE_SERVER;
        }
    }

    void option(Match match)
    {
        const auto index=at;
        const auto token=args[at++];
        auto value=match.attached;
        const auto id=match.form==Form::script ? OPT_LUA : match.id;
        if (id==OPT_LUA && context==window && !seen[OPT_CHECK]) result.mode=MODE_LUA;
        if (id==OPT_HELP || id==OPT_LICENSES || id==OPT_VERSION) {
            result.action=id;
            return;
        }
        if (match.form==Form::stop) {
            result.first=at;
            if (at==args.size()) fail("missing program after",token);
            return;
        }
        if (!value && match.form!=Form::flag && match.form!=Form::color) {
            if (at==args.size()) {
                if (id==OPT_CLIENT) result.mode=MODE_CLIENT;
                const char *reason=id==OPT_HOST ? "missing PID for --server" :
                    id==OPT_ID ? "missing session ID for --id" : id==OPT_PID ? "missing destination for" :
                    id==OPT_CLIENT ? "missing server PID" : "missing argument for";
                return fail(reason,id==OPT_HOST || id==OPT_ID || id==OPT_CLIENT ? nullptr : token);
            }
            value=args[at++];
        }
        [[maybe_unused]] int number=0;
        const auto *range=window_range(id);
        if (range) {
            const auto n=positive_decimal(value,true);
            if (n<range->low || n>range->high) return fail(nullptr,value,range);
            number=static_cast<int>(n);
        }
#ifdef _WIN32
        if (id==OPT_X || id==OPT_Y) {
            wchar_t *end=nullptr;
            errno=0;
            long pos=std::wcstol(value,&end,10);
            if (errno==ERANGE || end==value || *end) return fail(nullptr,token);
            number=static_cast<int>(pos);
        }
#endif
        if (match.form==Form::level) {
            if (equals(value,"info")) result.level=APP_INFO;
            else if (equals(value,"warning")) result.level=APP_WARNING;
            else if (equals(value,"error")) result.level=APP_ERROR;
            else if (equals(value,"none")) result.level=APP_SILENT;
            else return fail(
                "invalid --log-level value (expected info, warning, error or none)",value);
        }
        if (match.form==Form::color) {
            result.color=COLOR_AUTO;
            if (value) {
                if (equals(value,"always")) result.color=COLOR_ALWAYS;
                else if (equals(value,"never")) result.color=COLOR_NEVER;
                else if (!equals(value,"auto")) return fail(
                    "invalid --log-colorize value (expected auto, always or never)",value);
            }
        }
        if (id==OPT_CLIENT) {
            context=client;
            result.mode=MODE_CLIENT;
            result.client_index=index;
            if (lookup(value,client).id==OPT_HELP) { result.action=OPT_HELP; return; }
            if (!(result.pid=positive_decimal(value,true))) return fail("invalid PID",value);
            return;
        }
        if (id==OPT_HOST && !(result.pid=positive_decimal(value,false))) return fail("invalid server PID",value);
        if (id==OPT_ENV) {
            const auto eq=NativeView(value).find('=');
            if (!eq || eq==NativeView::npos) return fail("expected NAME=VALUE for",token);
        }
        if (value && !*value && !range && id!=OPT_TITLE && id!=OPT_IDENTITY && id!=OPT_CELLS && id!=OPT_PIXELS)
            return fail(nullptr,token);
        switch (id) {
        case OPT_ALLOW_FFI: case OPT_PIPE: case OPT_STDERR: case OPT_CHECK: case OPT_PID: case OPT_SERVER:
        case OPT_FORWARD: case OPT_DETACH: case OPT_HOST: case OPT_CURRENT: case OPT_ID:
        case OPT_X: case OPT_Y: case OPT_ICON: case OPT_COLUMNS: case OPT_ROWS:
        case OPT_OPACITY:
            if (seen[id]) return fail("duplicate option",token);
            [[fallthrough]];
        case OPT_LUA: case OPT_SHARE: case OPT_CLOSE: case OPT_HOLD:
            seen[id]=token;
            break;
        case OPT_DIRECTORY:
            if (result.directory)
                return fail("working directory already specified before",token);
            break;
        case OPT_CELLS: case OPT_PIXELS:
            if (result.grid)
                return fail("window size already specified before",token);
            break;
        default: break;
        }
        auto keep=[&] { return result.values.emplace_back(value).c_str(); };
        auto path_value=[&] {
            const auto retained=keep();
            if (context==client) {
                const size_t slot=at-1;
                size_t offset=match.attached ? NativeView(args[slot]).size()-NativeView(value).size() : 0;
                result.forwarding.push_back({slot,offset,retained});
            }
            return retained;
        };
        switch (id) {
        case OPT_LOGIN: result.login=true; break;
        case OPT_GUI:
            result.gui=true;
            if (!seen[OPT_CHECK]) result.mode=MODE_GUI;
            break;
        case OPT_BORDER: result.borderless=true; break;
        case OPT_PID: result.pid_target=keep(); break;
        case OPT_ID: result.session_id=keep(); break;
        case OPT_CONFIG: result.path=path_value(); break;
        case OPT_DIRECTORY: result.directory=path_value(); break;
        case OPT_TITLE: result.title=keep(); break;
        case OPT_IDENTITY: result.app_id=keep(); break;
        case OPT_LUA:
            result.named_app=match.id==OPT_APP;
            result.application=result.named_app ? keep() : path_value();
            break;
        case OPT_COLOR:
            if (result.color==COLOR_AUTO) result.forwarding.push_back({index,0,nullptr});
            break;
        case OPT_MAX: case OPT_FULL: result.window_mode=id; break;
        case OPT_CELLS: case OPT_PIXELS: result.grid=keep(); result.grid_pixels=id==OPT_PIXELS; break;
        case OPT_ENV: result.env.push_back(keep()); break;
        case OPT_OVERRIDE: result.changes.push_back(keep()); break;
        case OPT_TERM: last_term=value; break;
#ifdef _WIN32
        case OPT_NO_CONFIG: result.no_config=true; break;
        case OPT_CENTER: result.center=true; break;
        case OPT_ICON: result.icon=keep(); break;
        case OPT_X: result.x=number; break;
        case OPT_Y: result.y=number; break;
        case OPT_COLUMNS: result.cols=number; break;
        case OPT_ROWS: result.rows=number; break;
        case OPT_OPACITY: result.opacity=number; break;
#endif
        default: break;
        }
        if (id==OPT_CHECK) result.mode=MODE_CHECK;
        if (id==OPT_LUA) {
            if (origin==Origin::command && at==args.size() && lookup(value,context).id==OPT_HELP) {
                result.mode=MODE_LUA;
                result.action=OPT_HELP;
                return;
            }
            if (at<args.size() && !equals(args[at],"--"))
                return fail("expected '--' before",args[at]);
            result.first=at+(at<args.size());
        }
    }

    void validate()
    {
        if (context==server && !seen[OPT_SERVER]) return fail("--server is required with",args[1]);
        if (context==list || context==info) {
            result.current=seen[OPT_CURRENT];
            if (seen[OPT_CURRENT] && (seen[OPT_HOST] || seen[OPT_ID]))
                return fail("--current conflicts with --server or --id");
            if (!seen[OPT_CURRENT] && !seen[OPT_HOST]) return fail("missing --server PID");
            if (context==info && !seen[OPT_CURRENT] && !seen[OPT_ID]) return fail("missing --id ID");
        }
        if (context!=window && context!=client) return;
        if (seen[OPT_HOLD]) result.retention=HOLD_OUTPUT;
        else if (result.gui && !seen[OPT_CLOSE] && !seen[OPT_PIPE] && !seen[OPT_LUA])
            result.retention=KEEP_FAILED;
        result.share=seen[OPT_SHARE];
        if (seen[OPT_ALLOW_FFI] && !seen[OPT_LUA]) return fail("--allow-ffi requires --lua or --app");
        result.allow_ffi=seen[OPT_ALLOW_FFI];
        result.pipe_io=seen[OPT_PIPE];
        result.pipe_error=seen[OPT_STDERR];
        result.detach=seen[OPT_DETACH];
        result.forward=seen[OPT_FORWARD];
        result.external_pipe=result.pipe_io && !seen[OPT_LUA];
#ifdef _WIN32
        if (result.center && (seen[OPT_X] || seen[OPT_Y]))
            return fail("--center conflicts with --x or --y");
        result.has_x=seen[OPT_X];
        result.has_y=seen[OPT_Y];
        const bool dimensions=result.cols || result.rows;
        const bool placement=result.has_x || result.has_y || result.icon || result.center || result.opacity;
        if (placement || dimensions) {
            if (seen[OPT_CHECK] || seen[OPT_LUA])
                return fail("window settings conflict with --lua or --check-config");
            if (result.pipe_io && !result.gui)
                return fail("window settings with --pipe require --gui");
        }
        if (result.no_config && result.path) return fail("--no-config conflicts with --config");
        if (dimensions && result.grid)
            return fail("--columns or --rows conflicts with window size");
#endif
        if (seen[OPT_HOLD]) {
            if (seen[OPT_PIPE]) return fail("--hold conflicts with --pipe");
            if (seen[OPT_LUA]) return fail("--hold conflicts with --lua");
            if (seen[OPT_CHECK]) return fail("--hold conflicts with --check-config");
            if (seen[OPT_CLOSE]) return fail("--hold conflicts with --close-on-exit");
        }
        if (seen[OPT_STDERR] && !seen[OPT_PIPE]) return fail("--stderr requires --pipe");
        if (seen[OPT_DETACH] && (seen[OPT_LUA] || seen[OPT_PIPE]))
            return fail("--no-wait conflicts with --lua or --pipe");
        if (seen[OPT_FORWARD] && seen[OPT_LUA]) return fail("--client-environment conflicts with --lua");
        if (!result.env.empty() && (seen[OPT_LUA] || seen[OPT_CHECK]))
            return fail(seen[OPT_CHECK] ? "--env conflicts with --check-config" : "--env conflicts with --lua");
        if (!seen[OPT_LUA] && result.first<args.size() && !*args[result.first])
            return fail("empty program name");
        if (seen[OPT_CHECK]) {
            for (auto id : {OPT_PIPE,OPT_LUA,OPT_SHARE})
                if (seen[id]) return fail("--check-config conflicts with",seen[id]);
            if (result.first<args.size()) return fail("--check-config conflicts with",args[result.first]);
        }
        if (!seen[OPT_LUA] && result.first==args.size()) {
            if (seen[OPT_PIPE]) return fail("--pipe requires a program or --lua");
            if (context==client && !(origin==Origin::local_client && seen[OPT_DETACH]))
                return fail("missing program");
        }
    }

    void run()
    {
        start();
        bool leading=origin==Origin::command;
        while (result.valid && !result.action && !result.first && at<args.size()) {
            const NativeView token=args[at];
            // A client cannot use an empty name or the local cli command as its program.
            if (!token.starts_with('-') &&
                (context==window || (context==client && !token.empty() && !equals(token,"cli"))))
                break;
            auto match=lookup(token,context);
            if (leading && context==window && match.id==OPT_NONE) {
                const auto candidate=lookup(token,entry);
                if (candidate.id==OPT_CLIENT) match=candidate;
            }
            if (match.id==OPT_NONE && equals(token,"--script"))
                return fail("--script was removed. Use -c init.lua");
            if (match.id==OPT_NONE && equals(token,"--js"))
                return fail("--js was removed. Use --lua FILE or --app NAME");
            if (match.id==OPT_NONE) return fail("unrecognized option",args[at]);
            leading=leading && (match.id==OPT_LEVEL || match.id==OPT_COLOR);
            option(match);
        }
        if (!result.first) result.first=at;
        if (result.valid && !result.action) validate();
    }
};

Request::Request(Arguments input,Origin origin) : cli_request{}
{
    valid=true;
    level=APP_WARNING;
    Parser parser{input,origin,*this};
    parser.run();
    if (error.argument) error.argument=values.emplace_back(error.argument).c_str();
    if (!valid || action) return;
    // Apply the dedicated switch after every generic override, also on reload.
    if (parser.last_term) {
        term={'t','e','r','m','='};
        term+=parser.last_term;
        term_size=term.size()+1;
        changes.push_back(term.c_str());
    }
    environment=env.data();
    environment_count=env.size();
    overrides=changes.data();
    override_count=changes.size();
}

}

const cli_request *cli_parse(int argc, const native_char *const *argv)
try {
    using namespace termole::cli;
    if (argc<1 || !argv || std::find(argv,argv+argc,nullptr)!=argv+argc) return nullptr;
    return new Request({argv,static_cast<size_t>(argc)});
} catch (...) { return nullptr; }

void cli_release(const cli_request *request)
{
    delete static_cast<const termole::cli::Request*>(request);
}
