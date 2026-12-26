#ifdef _WIN32
#include "session/session.h"
#else
#include "platform/posix_session.h"
#endif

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

int main()
{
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
