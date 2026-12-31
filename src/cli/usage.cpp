#include "cli/usage.h"
#include "common/diagnostic.h"
#ifdef _WIN32
#include "common/win.h"
#endif

int usage_error(const char *topic, const char *reason, const native_char *arg)
{
    return report_cli_error(topic, {reason,arg});
}

int report_cli_error(const char *topic, cli_error error)
{
    try {
        std::string line="termen: ";
        line+=error.reason ? error.reason : "invalid argument for";
        if (const auto *r=error.range) {
            std::string name=r->key;
            for (char& c:name) if (c=='_') c='-';
            line+=" '--"+name+"' (expected "+std::to_string(r->low)+" to "+std::to_string(r->high)+")";
        }
        if (const auto *arg=error.argument) {
            line+=" '";
#ifdef _WIN32
            const auto bytes=termole::win::wide_to_utf8(arg);
            line+=bytes.empty() && *arg ? "<conversion failed>" : bytes;
#else
            line+=arg;
#endif
            line+="'";
        }
        line+='\n';
        if (topic) line+=std::string("Try 'termen")+topic+" --help' for more information.\n";
        app_diagnostic(line.data(),line.size());
    } catch (...) {
        // Never unwind through a C caller, even if formatting exhausts memory.
        constexpr char fallback[] = "termen: invalid command line\n";
        app_diagnostic(fallback, sizeof fallback - 1);
    }
    return topic ? 2 : 1;
}
