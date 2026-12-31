// Host tool. Keep line wrapping and troff escaping out of the executable.
#include "options.hpp"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
using std::string;
using std::string_view;

string read(const string& path)
{
    std::ifstream input(path,std::ios::binary);
    if (!input) throw std::runtime_error("cannot read "+path);
    return {std::istreambuf_iterator<char>(input),{}};
}

void update(const string& path,const string& text)
{
    if (std::ifstream(path) && read(path)==text) return;
    std::ofstream output;
    output.exceptions(std::ios::badbit|std::ios::failbit);
    output.open(path,std::ios::binary);
    output<<text;
    output.close();
}

string wrap(const string& spelling,const string& summary)
{
    string line=(spelling.starts_with("--") ? "      " : "  ")+spelling;
    if (line.size()>80) throw std::runtime_error("option too wide: "+spelling);
    string text;
    if (line.size()>30) { text=line+'\n'; line.clear(); }
    line.resize(32,' ');
    std::istringstream words(summary);
    for (string word;words>>word;) {
        if (word.size()>48) throw std::runtime_error("word too wide: "+word);
        if (line.size()+1+word.size()>80 && line.size()>32) {
            text+=line+'\n';
            line.assign(32,' ');
        }
        if (line.size()>32) line+=' ';
        line+=word;
    }
    return text+line+'\n';
}

string roff(string_view text,bool label=false)
{
    string out;
    bool italic=false;
    if (text.starts_with('.') || text.starts_with('\'')) out+="\\&";
    for (size_t i=0;i<text.size();++i) {
        const char c=text[i];
        const bool operand=label && ((c>='A' && c<='Z' && (!i || text[i-1]!='-')) ||
                                      (italic && (c=='.' || c=='x')));
        if (operand!=italic) out+=operand ? "\\fI" : "\\fB";
        italic=operand;
        if (c=='-' || c=='\\') out+='\\';
        out+=c;
    }
    return out;
}

string literal(string_view text)
{
    string out;
    for (char c:text) {
        if (c=='\n') out+="\\n";
        else {
            if (c=='"' || c=='\\') out+='\\';
            out+=c;
        }
    }
    return out;
}

void replace(string& text,string_view marker,const string& value)
{
    auto pos=text.find(marker);
    if (pos==string::npos) throw std::runtime_error("missing "+string(marker));
    text.replace(pos,marker.size(),value);
}
}

int main(int argc,char **argv)
try {
    if (argc!=5) throw std::runtime_error("expected template, version, header and manual");
    std::map<string,string> help;
    string manual;
    auto append=[&](const char *topics,const string& text) {
        std::istringstream modes(topics);
        for (string topic;modes>>topic;) {
#ifdef __APPLE__
            if (topic=="client") continue;
#endif
            if (topic=="all") {
                for (auto name:{"main","check","gui","js","server","cli","list","info","reload"})
                    help.try_emplace(name);
                for (auto& page:help) page.second+=text;
            } else help[topic]+=text;
        }
    };
    auto section=[&](const char *topics,string title) {
        append(topics,"\n"+title+":\n");
        manual+=".SS "+roff(title)+'\n';
    };
    auto describe=[&](option_id id,const char *topics,const char *argument,
                      string summary,const char *detail=nullptr) {
        using namespace termole::cli;
        auto opt=std::ranges::find(options,id,&Option::id);
        if (opt==std::end(options)) throw std::runtime_error("unknown option");
        string spelling;
        for (auto name:opt->names) {
            if (!spelling.empty()) spelling+=", ";
            spelling+=name;
            if (name.starts_with("--")) spelling+=argument;
        }
        if (auto r=window_range(id))
            summary+=" ("+std::to_string(r->low)+" to "+std::to_string(r->high)+")";
        append(topics,wrap(spelling,summary));
        string body=detail ? detail : summary;
        if (!detail) {
            body+='.';
            body.front()=static_cast<char>(std::toupper(static_cast<unsigned char>(body.front())));
        }
        manual+=".TP\n\\fB"+roff(spelling,true)+"\\fR\n"+roff(body)+'\n';
    };
    section("main client","Running a program");
    help["check"]+="\nChild settings:\n";
    describe(OPT_DIRECTORY,"main client check","=DIR","set the working directory relative to the caller",
        "Set the initial directory after applying configuration and overrides. A client resolves DIR relative to its own working directory.");
    describe(OPT_TERM,"main client check","=TERM","set the terminal type for the child",
        "Override the term setting after applying all -o options. This does not install a terminfo entry.");
    describe(OPT_LOGIN,"main client","","start a login shell (ignored in pipe mode)",
        "Prefix the first argument of a terminal child with a dash. The program decides whether this selects login behavior.");
    describe(OPT_ENV,"main client"," NAME=VALUE","set a child variable, overriding configuration (repeatable)",
        "Assign one variable to the external program. Later assignments to the same name win. Use NAME= to pass an empty value. Not valid with --js or --check-config.");
    describe(OPT_HOLD,"main client","","keep the window open after PROGRAM exits, then return its status on close",
        "Retain the final screen until the user closes the window. Incompatible with --pipe, --js, --check-config and --close-on-exit.");
    describe(OPT_EXECUTE,"main client"," PROGRAM [ARG...]","stop parsing options and run PROGRAM with the remaining arguments",
        "Either -e or -- ends option parsing. Use a separator to run a program whose name starts with a dash or matches a Termen command.");
    describe(OPT_JS,"main client"," FILE [-- ARG...]","run a QuickJS terminal application with optional arguments after --",
        "Run FILE in the built-in JavaScript runtime. Place terminal options before --js and script arguments after the separator. A final --js --help requests help. Use ./--help to name a file literally.");
    section("main client gui check js","Window");
    describe(OPT_GUI,"main","","keep failed child output visible unless --close-on-exit is set",
        "Keep the output of a failed child until the window closes. Pipe and JavaScript sessions do not use this retention policy.");
    describe(OPT_CLOSE,"main gui","","disable automatic retention of failed child output");
    describe(OPT_TITLE,"main client gui check"," TITLE","set the initial window title",
        "Use the last specified title. A required argument consumes the next token even when it looks like an option.");
    describe(OPT_IDENTITY,"main client gui check","=ID","set the application identity of the window",
        "Use ID as the application identity. The two long names are aliases.");
    describe(OPT_CELLS,"main client gui check","=COLSxROWS","set the grid size in cells, e.g. 100x30",
        "Set the initial grid in columns and rows. Specify only one size, in cells or pixels.");
    describe(OPT_PIXELS,"main client gui check","=WIDTHxHEIGHT","set the size in pixels instead of cells",
        "Set both dimensions in pixels, for example 960x640. Cannot be combined with -W.");
    describe(OPT_MAX,"main client gui","","start maximized",
        "Of --maximized and --fullscreen, the last one wins.");
    describe(OPT_FULL,"main client gui","","start in full screen");
    describe(OPT_BORDER,"main client gui js","","hide window decorations");
#ifdef _WIN32
    section("main gui","Windows placement");
    describe(OPT_ICON,"main gui"," FILE","use FILE as the window icon");
    describe(OPT_CENTER,"main gui","","center the window (incompatible with --x, --y)");
    describe(OPT_X,"main gui"," X","set the horizontal position in pixels");
    describe(OPT_Y,"main gui"," Y","set the vertical position in pixels");
    describe(OPT_COLUMNS,"main gui"," N","set the column count");
    describe(OPT_ROWS,"main gui"," N","set the row count");
    describe(OPT_OPACITY,"main gui"," N","set opacity in percent");
    describe(OPT_NO_CONFIG,"main gui check","","skip configuration files; keep scripts and overrides");
#endif
    section("main client check","Configuration and logging");
    describe(OPT_CHECK,"main","","validate settings and exit (silent on success)",
        "Evaluate the configuration, startup script and overrides without opening a terminal. Successful validation is silent at the default log level.");
    describe(OPT_CONFIG,"main client check","=FILE","read FILE instead of searching for a default configuration",
        "Use this TOML file exclusively. If repeated, the last file is used.");
    describe(OPT_SCRIPT,"main client check"," FILE","run a startup script before applying overrides",
        "Load FILE as a configuration script. Unlike --js, this does not replace the terminal program.");
    describe(OPT_OVERRIDE,"main client check","=[TABLE.]KEY=VALUE","set a configuration key after startup scripts (repeatable)",
        "Apply overrides in command-line order. Dedicated switches such as --term and --working-directory take priority.");
    describe(OPT_LEVEL,"main client check","=LEVEL","log info, warning (default), error or none",
        "Select the least severe diagnostic to show, or none to suppress logging. Use -d info with -C to see confirmation. The last level wins. Usage errors are always reported.");
    describe(OPT_COLOR,"main client check","[=WHEN]","color diagnostics always, never or auto (default)",
        "Attach WHEN to the option, as in -lnever or --log-colorize=never. With no argument, use auto. This does not color help output.");
    section("main client js","Standard streams");
    describe(OPT_PIPE,"main client js","","connect stdin and stdout to the caller (a display is still required)",
        "Connect the caller to a program or script. A graphical display is still required. Incompatible with --hold and --no-wait.");
    describe(OPT_STDERR,"main client js","","with --pipe, send errors to the caller instead of the window",
        "Forward standard error separately. Requires --pipe.");
    section("main server client","Server and client");
    describe(OPT_SERVER,"main","","listen for clients without opening a window",
        "Run in the foreground. Use --print-pid to announce readiness. This mode accepts server options only.");
    describe(OPT_PID,"server","=DEST","report readiness by writing the PID to a new file, 1 (stdout) or 2 (stderr)",
        "Write the PID and a newline once the listener is ready. Other all-numeric destinations are invalid. A PID file must not exist and is removed on normal shutdown. Wait for the complete line before starting the first client.");
#ifndef __APPLE__
    describe(OPT_CLIENT,"main"," PID","ask server PID to open a window",
        "On Linux and Windows, submit a program or JavaScript application to a running server. See SERVER AND CLIENT.");
    describe(OPT_DETACH,"client","","return once PROGRAM starts, without waiting for its exit",
        "Return 0 after a successful launch. The server keeps the window after the client exits. Cannot be used with --pipe or --js.");
    describe(OPT_FORWARD,"client","","replace the server environment with the client's (send only to trusted servers)",
        "Send the full environment to the server. It may contain credentials. Use only with a trusted server and an external program.");
#endif
    section("main list info","Session inspection");
    describe(OPT_SHARE,"main","","allow the same user to inspect this window with 'termen cli'",
        "Publish metadata for an independent window. This neither starts a server nor enables new windows on this process.");
    describe(OPT_HOST,"list info"," PID","query a shared window or server by process ID",
        "In a cli command this selects a host. It does not start a server.");
    describe(OPT_ID,"info"," ID","select the exact session returned by cli list",
        "Use with --server PID. A stale or mismatched session fails the query.");
    describe(OPT_CURRENT,"info","","look up this shared session using TERMOLE_SESSION_ID",
        "Verify the inherited session ID with its host. Cannot be combined with --id or --server.");
    section("all","Information");
    describe(OPT_LICENSES,"main","","display license texts and exit");
    describe(OPT_VERSION,"main","","print version and license information and exit");
    describe(OPT_HELP,"all","","display this help and exit");
    string header;
    for (const auto& [name,text]:help)
        header+="static const char help_"+name+"[] = \""+literal(text)+"\";\n";
    auto page=read(argv[1]);
    std::erase(page,'\r');
    replace(page,"@PROJECT_VERSION@",argv[2]);
    replace(page,"@man_options@",manual);
    update(argv[3],header);
    update(argv[4],page);
} catch (const std::exception& error) {
    std::cerr<<"CLI documentation: "<<error.what()<<'\n';
    return 1;
}
