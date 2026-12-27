#ifdef _WIN32
#include "session/session.h"
#else
#include "platform/posix_session.h"
#include <termios.h>
#include <unistd.h>
#endif

#include "core/clipboard.h"
#include "platform/pty.h"
#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>

static bool synchronized_output()
{
    using namespace std::chrono_literals;
    termole_vt *raw=nullptr;
    if (termole_vt_create(20,3,&raw)!=TERMOLE_CORE_OK) return false;
    std::unique_ptr<termole_vt,decltype(&termole_vt_free)> vt(raw,termole_vt_free);
    std::string replies;
    termole_vt_callbacks cb{};
    cb.userdata=&replies;
    cb.write_pty=[](void *p,const void *bytes,size_t n) {
        static_cast<std::string*>(p)->append(static_cast<const char*>(bytes),n);
    };
    termole_vt_set_callbacks(raw,&cb);
    auto send=[&](std::string_view seq) {
        for (char byte : seq)
            if (termole_vt_feed(raw,&byte,1)!=TERMOLE_CORE_OK) return false;
        return true;
    };
    auto delay=[&] { return termole_vt_render_delay(raw); };
    if (!send("\033P=1s\033\\") || !delay() || !send("\033P=2s\033\\") || delay()) return false;
    if (!send("\033P=1s\030\033P=1sX\033\\\033P=3s\033\\") || delay()) return false;
    if (!send("\033P=1s\033\\\033[?2026$p\033[?2026l") || delay() ||
        replies!="\033[?2026;1$y") return false;
    if (!send("\033[?2026h\033P=2s\033\\") || delay()) return false;
    for (auto release : {"\033[?2026l","\033c"}) {
        if (!send("\033[?2026htext") || !delay() || !send(release) || delay()) return false;
    }
    if (!send("\033[?2026h") || !delay() || termole_vt_resize_grid(raw,21,3,8,16) || delay()) return false;
    for (auto start : {"\033P=1s\033\\","\033[?2026h"}) {
        if (!send(start)) return false;
        auto ms=delay();
        if (!ms || ms>1000) return false;
        // Windows timers can wake before the requested interval has elapsed.
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(ms);
        while (std::chrono::steady_clock::now()<deadline)
            std::this_thread::sleep_until(deadline);
        replies.clear();
        const auto remaining=delay();
        if (remaining || !send("\033[?2026$p") || replies!="\033[?2026;2$y") {
            std::fprintf(stderr,"Sync timeout after %u ms: %u ms remaining, %zu reply bytes\n",
                         unsigned(ms),unsigned(remaining),replies.size());
            return false;
        }
    }
    return send("\033[?2026h") && delay();
}

static bool retained_frame()
{
    termole_vt *raw=nullptr;
    if (termole_vt_create(12,3,&raw)!=TERMOLE_CORE_OK) return false;
    std::unique_ptr<termole_vt,decltype(&termole_vt_free)> vt(raw,termole_vt_free);
    const std::string payload="跨列组合文本-abcdefghijklmnopqrstuvwxyz";
    std::string input="\033]66;w=3;"+payload+"\a\033]66;w=1;"+payload+"\033\\!";
    std::string accents;
    for (int i=0;i<16;++i) accents+="\u0301";
    input+=accents;
    const termole_frame *current=nullptr;
    if (termole_vt_feed(raw,input.data(),input.size())!=TERMOLE_CORE_OK ||
        termole_vt_resize(raw,9,3)!=TERMOLE_CORE_OK ||
        termole_vt_frame(raw,&current)!=TERMOLE_CORE_OK || current->cursor_column!=5) return false;
    auto retained=termole::SessionFrame::copy(1,*current);
    if (termole_vt_feed(raw,"\033c",2)!=TERMOLE_CORE_OK ||
        termole_vt_frame(raw,&current)!=TERMOLE_CORE_OK || current->extended) return false;
    vt.reset();
    auto view=retained.view();
    size_t count=0;
    auto points=termole_frame_codepoints(&view,3,&count);
    if (!points || count!=33 || points[0]!=U'跨' || points[count-1]!='z') return false;
    termole::FrameSelection selection;
    selection.begin(0);
    selection.focus=4;
    return selection.text(retained)==payload+payload+"!"+accents;
}

static bool clipboard_reader()
{
    using namespace std::chrono_literals;
#ifdef _WIN32
    termole::SessionOptions options;
    options.program=L"cmd.exe";
    options.arguments={L"/d",L"/q",L"/c",L"set /p x= & echo \033]52;p;5Lit5paH\a\033]52;c;?\a & set /p y="};
    auto result=termole::NativeSession::create(options);
    if (!result) return false;
    auto &session=*result;
    auto notify=[&]{return session->write("ok\r").has_value();};
#else
    termole::platform::PosixSessionOptions options;
    options.arguments={"/bin/sh","-c","read x; printf '\\033]52;p;5Lit5paH\\007\\033]52;c;?\\007'; read y"};
    std::string error;
    auto session=termole::platform::PosixSession::create(options,error);
    if (!session) return false;
    auto notify=[&]{return session->write("ok\r",error);};
#endif
    session->set_osc52(OSC52_COPY);
    if (!notify()) return false;
    osc52_batch batch{};
    const auto deadline=std::chrono::steady_clock::now()+5s;
    do {
        std::this_thread::sleep_for(10ms);
        session->take_osc52(&batch);
    } while (!batch.count && std::chrono::steady_clock::now()<deadline);
    session->set_osc52(OSC52_DISABLED);
    const auto &r=batch.items[0];
    bool ok=batch.count==1 && r.target=='p' && r.text && std::string_view(r.text,r.size)=="中文";
    osc52_release(&batch);
    return notify() && ok;
}

static bool clipboard_wire(bool multi)
{
    using namespace termole::platform;
    const std::string stream = multi ? "\033]52;cp;5Lit5paH\a\033]52;pc;?\033\\\033]52;sc;?\a"
                                     : "\033]52;p;5Lit5paH\a";
    PtyOptions options;
#ifdef _WIN32
    options.arguments = {"cmd.exe","/d","/q","/c","echo " + stream + "END52"};
#else
    options.arguments = {"/bin/sh","-c","printf '%s' '" + stream + "END52'"};
#endif
    std::string error;
    auto pty = Pty::spawn(options,error);
    if (!pty) { std::fprintf(stderr,"%s\n",error.c_str()); return false; }
    std::string wire;
    char buf[512];
    while (wire.size()<4096 && wire.find("END52")==wire.npos) {
        auto n = pty->read(buf,sizeof buf);
        if (n<=0) break;
        wire.append(buf,n);
    }
    if (pty->wait()!=0 || wire.size()>4096 || wire.find("END52")==wire.npos) return false;
    pty->close();
    termole_vt *raw=nullptr;
    if (termole_vt_create(80,24,&raw)!=TERMOLE_CORE_OK) return false;
    std::unique_ptr<termole_vt,decltype(&termole_vt_free)> vt(raw,termole_vt_free);
    vt_osc52_policy(raw,multi ? OSC52_ENABLED : OSC52_COPY);
    for (char c : wire) if (termole_vt_feed(raw,&c,1)) return false;
    osc52_batch batch{};
    vt_osc52_take(raw,&batch);
    vt.reset();
    bool ok = batch.count==(multi ? 3u : 1u);
    for (size_t i=0;ok && i<batch.count;++i) {
        const auto &r=batch.items[i];
        ok = r.target==(multi ? "cps"[i] : 'p') && r.alternate==(multi ? "pcc"[i] : 0) &&
            r.bell==(i!=1) && r.query==(i!=0) &&
            (i ? !r.text : r.text && std::string_view(r.text,r.size)=="中文");
    }
    if (!ok) {
        std::fprintf(stderr,"OSC52 multi=%d count=%zu wire:",multi,batch.count);
        for (unsigned char c : wire) std::fprintf(stderr," %02x",unsigned(c));
        std::fputc('\n',stderr);
    }
    osc52_release(&batch);
    return ok;
}

// Exercise the actual session writer, independently of the VT callback fixture.
static int report_child()
{
#ifdef _WIN32
    if (!SetConsoleMode(GetStdHandle(STD_INPUT_HANDLE),ENABLE_VIRTUAL_TERMINAL_INPUT) ||
        !SetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE),ENABLE_PROCESSED_OUTPUT|ENABLE_VIRTUAL_TERMINAL_PROCESSING))
        return 21;
#else
    termios mode{};
    if (tcgetattr(STDIN_FILENO,&mode)) return 21;
    cfmakeraw(&mode);
    if (tcsetattr(STDIN_FILENO,TCSANOW,&mode)) return 21;
#endif
    std::fputs("REPORT-READY",stdout);
    std::fflush(stdout);
    if (std::getchar()!='!') return 22;
    std::string questions,expected;
    for (int i=0;i<1100;i++) {
        questions+="\033[16t";
        expected+="\033[6;1;1t";
    }
    questions+="\033[18t";
    expected+="\033[8;10;40t";
    if (std::fwrite(questions.data(),1,questions.size(),stdout)!=questions.size() || std::fflush(stdout))
        return 23;
    for (char c:expected) if (std::getchar()!=c) return 24;
    return 0;
}

static bool report_burst(const char *exe)
{
    using namespace std::chrono_literals;
#ifdef _WIN32
    (void)exe;
    wchar_t path[32768];
    DWORD n=GetModuleFileNameW(nullptr,path,32768);
    if (!n || n>=32768) return false;
    termole::SessionOptions options;
    options.program=path;
    options.arguments={L"--reports"};
    auto result=termole::NativeSession::create(options);
    if (!result) return false;
    auto &session=*result;
    auto text=[&]{return session->screen_text();};
    auto start=[&]{return session->resize(40,10,1,1) && session->write("!");};
    auto status=[&]{return session->exit_code().value_or(-1);};
#else
    termole::platform::PosixSessionOptions options;
    options.arguments={exe,"--reports"};
    std::string error;
    auto session=termole::platform::PosixSession::create(options,error);
    if (!session) return false;
    auto text=[&]{return session->text();};
    auto start=[&]{return session->resize(40,10,error,1,1) && session->write("!",error);};
    auto status=[&]{return session->wait();};
#endif
    const auto deadline=std::chrono::steady_clock::now()+5s;
    while (text().find("REPORT-READY")==std::string::npos) {
        if (!session->running() || std::chrono::steady_clock::now()>deadline) return false;
        std::this_thread::sleep_for(5ms);
    }
    if (!start()) return false;
    while (session->running() && std::chrono::steady_clock::now()<deadline)
        std::this_thread::sleep_for(5ms);
    int code=session->running() ? -1 : status();
    if (code) std::fprintf(stderr,"PTY report burst status %d\n",code);
    return code==0;
}

int main(int argc,char **argv)
{
    if (argc==2 && std::string_view(argv[1])=="--reports") return report_child();
    if (!report_burst(argv[0])) return 1;
    if (!clipboard_reader()) {
        std::fputs("Missing OSC 52 copy in the session reader\n",stderr);
        return 1;
    }
    if (!clipboard_wire(false) || !clipboard_wire(true)) return 1;
    if (!synchronized_output()) {
        std::fputs("Synchronized output release or mode query failed\n",stderr);
        return 1;
    }
    if (!retained_frame()) {
        std::fputs("Lost extended text after reflow or reset\n",stderr);
        return 1;
    }
    using namespace std::chrono_literals;
#ifdef _WIN32
    termole::SessionOptions options;
    options.program = L"cmd.exe";
    options.arguments = { L"/d", L"/q" };
    auto result = termole::NativeSession::create(options);
    if (!result) {
        std::fprintf(stderr, "%s\n", result.error().message.c_str());
        return 1;
    }
    auto& session = *result;
    const auto resize = [&] { return session->resize(100, 30).has_value(); };
    const auto write = [&](std::string_view bytes) { return session->write(bytes).has_value(); };
    const auto text = [&] { return session->screen_text(); };
    const auto ended = [&] { return !session->running(); };
    const auto exit_code = [&] { return session->exit_code().value_or(-1); };
    const std::string_view print = "set VAR=READY\recho SESSION-%VAR%\r";
    const std::string_view quit = "exit /b 7\r";
#else
    std::string error;
    termole::platform::PosixSessionOptions options;
    options.arguments = { "/bin/sh" };
    auto session = termole::platform::PosixSession::create(options, error);
    if (!session) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    const auto resize = [&] { return session->resize(100, 30, error); };
    const auto write = [&](std::string_view bytes) { return session->write(bytes, error); };
    const auto text = [&] { return session->text(); };
    const auto ended = [] { return true; };
    const auto exit_code = [&] { return session->wait(); };
    const std::string_view print = "printf 'SESSION-%s\\n' READY\r";
    const std::string_view quit = "exit 7\r";
#endif

    const auto wait_until = [](const auto& predicate) {
        const auto deadline = std::chrono::steady_clock::now() + 5s;
        while (!predicate() && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(20ms);
        return predicate();
    };
    if (!resize() || !write(print)) {
        std::fputs("Could not configure or write to the session\n", stderr);
        return 1;
    }
    if (!wait_until([&] { return text().find("SESSION-READY") != std::string::npos; })) {
        std::fputs("The session did not display the shell response\n", stderr);
        return 1;
    }
#ifndef _WIN32
    if (!write("printf '\\033]66;w=3;extended-payload\\007\\n'\r") ||
        !wait_until([&] {
            auto frame=session->frame_after(0);
            if (!frame) return false;
            auto view=frame->view();
            for (size_t i=0;i<frame->cells.size();++i) {
                if (!frame->cells[i].sized) continue;
                size_t count=0;
                auto cp=termole_frame_codepoints(&view,i,&count);
                return cp && count==16 && cp[15]=='d' && frame->cells[i].width==3;
            }
            return false;
        })) {
        std::fputs("Missing OSC 66 payload in PTY frame\n",stderr);
        return 1;
    }
#endif
    if (!write(quit) || !wait_until(ended) || exit_code() != 7) {
        std::fputs("The session did not report exit code 7\n", stderr);
        return 1;
    }
    return 0;
}
