#include "cli/parser.h"
#include <cstdio>
#include <algorithm>
#include <initializer_list>

using namespace termole;
using namespace termole::cli;

static int failures;
static size_t check(std::initializer_list<const char*> tokens, cli_mode mode, bool valid,
                     option_id action=OPT_NONE, Origin origin=Origin::command)
{
    std::vector<NativeText> values;
    for (std::string_view token : tokens) values.emplace_back(token.begin(),token.end());
    std::vector<const native_char*> argv;
    for (const auto& value : values) argv.push_back(value.c_str());
    const auto before=argv;
    Request result(argv,origin);
    if (result.mode!=mode || result.valid!=valid || result.action!=action || before!=argv) {
        std::fprintf(stderr,"expected mode %d valid %d action %d, got %d %d %d for",
            mode,valid,action,result.mode,result.valid,result.action);
        for (auto token : tokens) std::fprintf(stderr," [%s]",token);
        std::fprintf(stderr,"\n");
        ++failures;
    }
    return result.first;
}

static bool retained_options()
{
    std::vector<NativeText> values;
    for (std::string_view s : {"t","--title","one","-T","two","--cwd=dir","-F","-m","-o","term=first","--env","A=1","-t","last","--env","B=2"})
        values.emplace_back(s.begin(),s.end());
    std::vector<const native_char*> tokens;
    for (auto& item:values) tokens.push_back(item.c_str());
    const auto *r=cli_parse(static_cast<int>(tokens.size()),tokens.data());
    if (!r) return false;
    for (auto& item:values) item.assign(512,'!');
    values.clear();
    bool ok=r->valid && r->window_mode==OPT_MAX && r->title && r->directory &&
        std::ranges::equal(NativeView(r->title),std::string_view("two")) &&
        std::ranges::equal(NativeView(r->directory),std::string_view("dir")) &&
        r->override_count==2 && r->environment_count==2 &&
        std::ranges::equal(NativeView(r->overrides[0]),std::string_view("term=first")) &&
        std::ranges::equal(NativeView(r->overrides[1]),std::string_view("term=last")) &&
        std::ranges::equal(NativeView(r->environment[0]),std::string_view("A=1")) &&
        std::ranges::equal(NativeView(r->environment[1]),std::string_view("B=2"));
    cli_release(r);
    NativeText invalid{'-','-','b','a','d'};
    const native_char *bad[]={invalid.c_str(),invalid.c_str()};
    Request error(bad);
    invalid.assign(512,'!');
    return ok && !error.valid && error.error.argument &&
        std::ranges::equal(NativeView(error.error.argument),std::string_view("--bad"));
}

int main()
{
    if (!retained_options()) { std::fputs("lost retained options\n",stderr); ++failures; }
    check({"termen"},MODE_WINDOW,true);
    check({"t","--help"},MODE_WINDOW,true,OPT_HELP);
    check({"t","--version"},MODE_WINDOW,true,OPT_VERSION);
    check({"t","--licenses"},MODE_WINDOW,true,OPT_LICENSES);
    check({"t","--server","--print-pid=1"},MODE_SERVER,true);
    check({"t","--server","-S"},MODE_SERVER,false);
    check({"t","--cwd=."},MODE_WINDOW,true);
    check({"t","-s","-s"},MODE_SERVER,false);
    check({"t","-p","--help"},MODE_SERVER,false);
    check({"t","-C","--class=id","--term=x","-W","80x24"},MODE_CHECK,true);
    check({"t","-C","--env","X=1"},MODE_CHECK,false);
    check({"t","--gui","--help"},MODE_GUI,true,OPT_HELP);
    check({"t","--allow-ffi","--lua","app.lua"},MODE_LUA,true);
    check({"t","--allow-ffi"},MODE_WINDOW,false);
    check({"t","--lua"},MODE_LUA,false);
    check({"t","--lua","a","bad"},MODE_LUA,false);
    check({"t","--lua","--help"},MODE_LUA,true,OPT_HELP);
    check({"t","--pipe","--lua","t.lua","--","a b"},MODE_LUA,true);
    check({"t","--app","files","--","."},MODE_LUA,true);
    check({"t","--app","files","bad"},MODE_LUA,false);
    check({"t","-dnone","-lalways","--log-colorize=auto"},MODE_WINDOW,true);
    check({"t","--env=bad"},MODE_WINDOW,false);
    check({"t","-T","--help","--bad"},MODE_WINDOW,false);
    check({"t","-D",".","--cwd","."},MODE_WINDOW,false);
    check({"t","--pipe","-H"},MODE_WINDOW,false);
    check({"t","--stderr"},MODE_WINDOW,false);
    check({"t","--"},MODE_WINDOW,false);
    if (check({"t","-e","--help",""},MODE_WINDOW,true)!=2 ||
        check({"t","--","cli","--help"},MODE_WINDOW,true)!=2 ||
        check({"t","--lua","a","--","--help",""},MODE_LUA,true)!=4 ||
        check({"t","p","--help"},MODE_WINDOW,true)!=1) ++failures;
    check({"t","reload","4294967296"},MODE_RELOAD,false);
    check({"t","reload","1"},MODE_RELOAD,true);
    check({"t","cli","--help"},MODE_CLI,true,OPT_HELP);
    check({"t","cli","list","--server","1"},MODE_LIST,true);
    check({"t","cli","info","--current"},MODE_INFO,true);
    check({"t","cli","info","--current","--id","x"},MODE_INFO,false);
    check({"t","cli","info","--id","--help"},MODE_INFO,false);
#ifdef _WIN32
    check({"t","--gui","--x","1","--center"},MODE_GUI,false);
    check({"t","--columns","90","-W","90x24"},MODE_WINDOW,false);
    check({"t","--columns","90"},MODE_WINDOW,true);
    check({"t","--rows","24","--x","3"},MODE_WINDOW,true);
    check({"t","--center","--pipe","cmd"},MODE_WINDOW,false);
    check({"t","--center","--lua","test.lua"},MODE_LUA,false);
    check({"t","--center","-C"},MODE_CHECK,false);
    check({"t","--gui","--no-config","-c","file"},MODE_GUI,false);
    check({"t","--no-config","-o","term=test"},MODE_WINDOW,true);
    check({"t","--gui","--profile","test"},MODE_GUI,false);
    check({"t","--gui","--icon=a.ico","--opacity","99"},MODE_GUI,true);
    check({"t","--gui","--columns","1","--rows","1000","--opacity","10"},MODE_GUI,true);
    check({"t","--gui","--opacity","100"},MODE_GUI,true);
    check({"t","--gui","--opacity","9"},MODE_GUI,false);
#endif
    check({"t","--c-gui"},MODE_WINDOW,false);
#ifndef __APPLE__
    check({"t","-dinfo","--client","1","-N","--help"},MODE_CLIENT,true,OPT_HELP);
    check({"t","--client","1","-dbad","--help"},MODE_CLIENT,false);
    check({"t","--client","1","--lua","a","--","--help"},MODE_CLIENT,true);
    check({"t","--client","1","-N","--pipe","p"},MODE_CLIENT,false);
    check({"t","--client","1","--env","X=","-E","p"},MODE_CLIENT,true);
    check({"t","--client","1","-N"},MODE_CLIENT,false);
    check({"t","--client","1","cli"},MODE_CLIENT,false);
    check({"t","--client","1",""},MODE_CLIENT,false);
    check({"t","-N"},MODE_CLIENT,true,OPT_NONE,Origin::local_client);
#endif
    return failures ? 1 : 0;
}
