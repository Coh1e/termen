// Exercise installed terminal applications through the same PTY and frame path as X11.
#include "platform/posix_session.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <thread>

using namespace std::chrono_literals;
using namespace termole::platform;

static bool until(auto predicate)
{
    const auto deadline=std::chrono::steady_clock::now()+6s;
    do {
        if (predicate()) return true;
        std::this_thread::sleep_for(20ms);
    } while (std::chrono::steady_clock::now()<deadline);
    return false;
}

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr,"%s:%d %s: %s\n",argv[1],__LINE__,#expr,error.c_str()); return 1; } } while (0)

int main(int argc,char **argv)
{
    if (argc!=3) return 2;
    const std::string app=argv[1];
    std::string error;
    char home[]="/tmp/termole-app-XXXXXX";
    CHECK(mkdtemp(home));
    struct Cleanup {
        const char *dir;
        ~Cleanup() { std::error_code ec; std::filesystem::remove_all(dir,ec); }
    } cleanup{home};
    PosixSessionOptions opts;
    opts.columns=110;
    opts.rows=36;
    opts.working_directory=home;
    std::string command;
    if (app=="tmux")
        command=R"(printf '%s\n' 'set -g mouse on' 'set -g destroy-unattached on' 'set -g default-command "exec /bin/sh -i"' > probe.conf; "$1" -S "$HOME/socket" -f "$HOME/probe.conf" new-session -s probe)";
    else if (app=="fzf")
        command=R"(choice=$(printf 'apple\nbanana\ncherry\n' | "$1") && [ "$choice" = banana ] && printf 'SELECTED=%s\n' "$choice")";
    else if (app=="htop") command=R"("$1" -d 3 -p $$)";
    else if (app=="btop") command=R"("$1" --update 500)";
    else return 2;
    opts.arguments={"/bin/sh","-c",
        "unset TMUX TMUX_PANE FZF_DEFAULT_OPTS FZF_DEFAULT_OPTS_FILE NO_COLOR XDG_CONFIG_HOME HTOPRC; "
        "export TERM=xterm-256color LC_ALL=C.UTF-8 HOME=$PWD SHELL=/bin/sh PS1='PANE> '; "
        "echo ORIGINAL-SCREEN; "+command+
        "; rc=$?; echo RETURN=$rc; read -r line; echo AFTER=$line; exit $rc","probe",argv[2]};
    auto session=PosixSession::create(opts,error);
    CHECK(session);
    auto send=[&](std::string_view input){ return session->write(input,error); };
    auto has=[&](const char *value){ return session->text().find(value)!=std::string::npos; };
    auto visible=[&](const char *value){ return until([&]{return has(value);}); };
    CHECK(until([&]{return session->modes().alternate_screen;}));
    if (app=="fzf") {
        CHECK(visible("cherry") && has("banana") && has("apple"));
        CHECK(send("ban"));
        CHECK(until([&]{return has("banana") && !has("apple") && !has("cherry") && has("1/3");}));
        CHECK(send("\r") && visible("SELECTED=banana"));
    } else if (app=="tmux") {
        CHECK(until([&]{return has("PANE>") && session->modes().mouse_tracking;}));
        CHECK(send("printf 'LEFT-%s\\n' ONE\r") && visible("LEFT-ONE"));
        CHECK(send("\002%"));
        CHECK(until([&]{
            const auto text=session->text();
            auto first=text.find("PANE>");
            return first!=std::string::npos && text.find("PANE>",first+5)!=std::string::npos &&
                   text.find("│")!=std::string::npos;
        }));
        CHECK(send("printf 'RIGHT-%s\\n' TWO\r") && visible("RIGHT-TWO"));
        CHECK(send("\002o") && send("printf 'SWITCH-%s\\n' THREE\r") && visible("SWITCH-THREE"));
        CHECK(send("\002z"));
        CHECK(until([&]{return has("LEFT-ONE") && has("SWITCH-THREE") && !has("RIGHT-TWO");}));
        CHECK(session->resize(124,40,error));
        // Wait for tmux to process SIGWINCH and move its status line before
        // asking the zoomed pane for the new kernel PTY dimensions.
        CHECK(until([&]{
            auto f=session->frame_after(0);
            return f && f->rows==40 && f->columns==124 && f->cells[39*124].codepoints[0]=='[';
        }));
        // tmux may defer the pane ioctl beyond the client repaint.
        CHECK(send("for i in 1 2 3 4 5 6 7 8 9 10; do stty size; sleep .1; done; echo DONE\r"));
        CHECK(visible("\nDONE") && has("39 124\nDONE"));
        CHECK(send("\002z") && visible("RIGHT-TWO"));
        CHECK(send("exit\r") && until([&]{return !has("LEFT-ONE") && has("RIGHT-TWO");}));
        CHECK(send("exit\r"));
    } else {
        const char *marker=app=="htop" ? "Help" : "cpu";
        CHECK(visible(marker));
        CHECK(session->resize(132,44,error));
        CHECK(until([&]{
            auto frame=session->frame_after(0);
            if (!frame || frame->columns!=132 || frame->rows!=44 || !has(marker)) return false;
            // Old 110x36 content alone cannot satisfy the new bottom row.
            for (size_t i=43*132;i<frame->cells.size();++i)
                if (frame->cells[i].codepoints[0]>' ') return true;
            return false;
        }));
        for (int i=0;i<2;++i) {
            std::this_thread::sleep_for(650ms);
            auto initial=session->text();
            auto before=session->frame_after(0);
            CHECK(before && until([&]{
                auto next=session->frame_after(before->revision);
                return next && next->output_serial>before->output_serial && has(marker) && initial!=session->text();
            }));
        }
        CHECK(send("q"));
    }
    CHECK(visible("RETURN=0") && has("ORIGINAL-SCREEN"));
    auto modes=session->modes();
    CHECK(!modes.alternate_screen && !modes.mouse_tracking && !modes.application_cursor);
    auto frame=session->frame_after(0);
    CHECK(frame && frame->cursor_visible);
    CHECK(send("continued\r") && visible("AFTER=continued"));
    CHECK(until([&]{return !session->running();}) && session->wait()==0);
    return 0;
}
