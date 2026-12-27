#include "core/utf8.h"
#include "core/frame.h"
#include "core/terminal.h"
extern "C" {
#include "gui/software.h"
}
#include <cstdio>
#include <thread>
#include <string_view>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"%d: %s\n",__LINE__,#x); return 1; } } while (0)
#define IMG "\033P7q#2!7~\033\\"

namespace termole {
struct StringStateProbe {
    static bool pending(const Terminal& t) { return t.tabs_.empty(); }
    static size_t capacity(const Terminal& t) { return t.request_.capacity(); }
};
}

static size_t tile_pixels(termole::Terminal& t)
{
    auto frame=t.snapshot();
    size_t count=0;
    for (const auto& cell:frame.cells) if (cell.tile) count+=cell.tile->pixels.size();
    return count;
}

static int interrupted_strings()
{
    termole::Terminal t(20,4);
    t.commit_size(9,18,false);
    std::string replies;
    t.set_response_handler([&](std::string_view s){ replies+=s; });
    termole::Utf8Decoder decoder;
    auto write=[&](std::string_view s) {
        for (char byte:s) decoder.feed(&byte,1,[&](char32_t cp){ t.input(cp,decoder.malformed()); });
    };
    write("\033[3g\033]99;i=split;hel");
    t.resize(20,5);
    write("lo\a\t\033[6n\033[?737769$p");
    CHECK(replies=="\033[1;9R\033[?737769;1$y");
    replies.clear();
    write("\033[3g\033P7q#2");
    t.resize(20,6);
    write("\030\r\033[I\033[6n");
    CHECK(!tile_pixels(t) && replies=="\033[1;9R");
    replies.clear();
    write("\r\033[3g\xe4");
    t.resize(20,7);
    write("\xb8\xad\033[6n\t\033[6n");
    CHECK(replies=="\033[1;3R\033[1;9R" && !tile_pixels(t));

    using Probe=termole::StringStateProbe;
    const std::string payload(1024*1024,'$');
    for (std::string_view end : {"\033\\","\302\234","\030","\032","\033X\033\\"}) {
        replies.clear();
        write("\033c\033[3g\033P7q#2");
        t.resize(10,4);
        write(payload);
        CHECK(Probe::capacity(t)>=payload.size());
        CHECK(Probe::pending(t));
        write("!4~");
        t.resize(32,6);
        CHECK(Probe::pending(t));
        if (end.starts_with("\033X")) {
            write(end.substr(0,2));
            CHECK(Probe::pending(t) && Probe::capacity(t)<=65536);
            write(end.substr(2));
            CHECK(!tile_pixels(t));
        } else write(end);
        CHECK(!Probe::pending(t));
        CHECK(Probe::capacity(t)<=65536);
        write("\033[H\033[3I\033[6n");
        CHECK(replies=="\033[1;25R");
        CHECK(tile_pixels(t)==((end=="\033\\" || end=="\302\234") ? 24 : 0));
    }

    return 0;
}

static int cancelled_sixel()
{
    termole::Terminal t(20,4);
    std::string replies;
    t.set_response_handler([&](std::string_view s){ replies+=s; });
    auto write=[&](std::string_view s){ for (unsigned char c:s) t.input(c); };
    write("A\033P7q#2!4~\033\\B");
    CHECK(t.text().starts_with("AB"));
    CHECK(tile_pixels(t)==24);
    auto original=t.snapshot().cells[1].tile;
    CHECK(original && original->pixels.size()==24);
    write("\033P7q#2~\030\033P$qm\033\\");
    CHECK(replies=="\033P1$r0m\033\\" && tile_pixels(t)==24 && t.snapshot().cells[1].tile==original);
    replies.clear();
    t.configure_sixel(false);
    write("\033P7q~\033\\\033[c");
    CHECK(!tile_pixels(t) && replies=="\033[?62;22;28c");
    CHECK(original->pixels.size()==24);
    t.configure_sixel(true);
    t.commit_size(2,6,false);
    write("\033c\033P7q#2!4~\033\\");
    t.input(U'中');
    CHECK(tile_pixels(t)==24 && t.snapshot().cells[1].continuation);
    write("\033[1;2HX");
    CHECK(tile_pixels(t)==24 && !t.snapshot().cells[1].continuation);
    write("\033[H\033[X");
    CHECK(tile_pixels(t)==12 && !t.snapshot().cells[0].tile);
    write("\033[2K");
    CHECK(!tile_pixels(t));
    return 0;
}

static int image_lifetime()
{
    termole::Terminal t(8,3);
    t.commit_size(2,3,false);
    auto write=[&](std::string_view text){ for (unsigned char c:text) t.input(c); };
    auto paint=[&]{ write("\033P7q#2!6~\033\\"); };
    paint();
    write("\033[1;2H\033[1X");
    {
        auto held=t.snapshot();
        CHECK(tile_pixels(t)==30 && !held.cells[1].tile);
        for (int i:{0,2,8,9,10}) {
            auto tile=held.cells[i].tile;
            CHECK(tile && tile->pixels.size()==6 && tile==t.snapshot().cells[i].tile);
            for (auto color:tile->pixels) CHECK(color==0xffcc2121);
        }
        write("\033[2K");
        auto after=t.snapshot();
        CHECK(!after.cells[0].tile && !after.cells[2].tile && tile_pixels(t)==18);
        CHECK(held.cells[0].tile->pixels[0]==0xffcc2121);
        for (int i:{8,9,10}) CHECK(after.cells[i].tile==held.cells[i].tile);
    }
    write("\033[?1049h");
    CHECK(!tile_pixels(t));
    paint();
    write("\033[2J");
    CHECK(!tile_pixels(t));
    paint();
    write("\033[?1049;25l");
    CHECK(tile_pixels(t)==18);
    write("\033[?1049h");
    CHECK(!tile_pixels(t));
    write("\033[?1049l\033[2J\033[H");
    CHECK(!tile_pixels(t));
    paint();
    write("\r\n\r\n");
    CHECK(tile_pixels(t)==18 && t.snapshot().cells[0].tile);
    write("\033[2J");
    CHECK(!tile_pixels(t) && t.snapshot(1).cells[0].tile);
    write("\033[3J");
    CHECK(!t.scrollback_line_count() && !tile_pixels(t));
    write("\033[3;8H");
    paint();
    CHECK(tile_pixels(t)==12 && t.snapshot().cells[15].tile && t.snapshot().cells[23].tile);
    write("\033[2J");
    CHECK(!tile_pixels(t));
    paint();
    write("\033c");
    CHECK(!tile_pixels(t) && !t.scrollback_line_count());
    return 0;
}

static int controls()
{
    using T=termole::Terminal;
    T t(80,24);
    t.commit_size(9,17,false);
    std::string replies;
    t.set_response_handler([&](std::string_view s){ replies+=s; });
    auto write=[&](std::string_view s){ for (unsigned char c:s) t.input(c); };
    write("\033[?1;1S\033[?1;3;1S\033[?1;4S\033[?2;1S\033[?2;3;3;6S\033[?2;4S");
    CHECK(replies=="\033[?1;0;1024S\033[?1;0;2S\033[?1;0;1024S\033[?2;0;720;408S\033[?2;0;3;6S\033[?2;0;3;6S");
    write("\033P7q#3!4~\033\\");
    CHECK(!t.snapshot().cells[0].tile);
    write("\033P7q#3!3~\033\\");
    CHECK(t.snapshot().cells[0].tile && t.snapshot().cells[0].tile->pixels[0]==0xff3333cc);
    replies.clear();
    write("\033[?1;2S\033[?2;2S\033[?2;4S\033[?1;3;0;0;0S");
    CHECK(replies=="\033[?1;0;1024S\033[?2;0;720;408S\033[?2;0;10000;10000S");
    replies.clear();
    t.configure_sixel(false);
    write("\033c\033[?1;1S\033[?2;1S");
    CHECK(replies.empty() && !t.snapshot().cells[0].tile);
    for (bool enabled:{true,false}) {
        t.configure_sixel(enabled);
        for (auto p:{T::ClipboardPolicy::Copy,T::ClipboardPolicy::Paste,T::ClipboardPolicy::Disabled,T::ClipboardPolicy::Enabled}) {
            t.clipboard_policy(p);
            replies.clear();
            write("\033[c\033[0c");
            std::string prefix=enabled ? "\033[?62;4;22;28" : "\033[?62;22;28";
            prefix+=(p==T::ClipboardPolicy::Copy || p==T::ClipboardPolicy::Enabled) ? ";52c" : "c";
            CHECK(replies==prefix+prefix);
        }
    }
    CHECK(t.set_terminfo_name("xterm"));
    for (auto [query,reply]:{std::pair<std::string_view,std::string_view>{"\033P$qm\033\\","\033P1$r0m\033\\"},
                             {"\033P+q544e\033\\","\033P1+r544e=787465726D\033\\"},{"\033P=1s\033\\",""}}) {
        for (size_t i=1;i<query.size();i++) {
            replies.clear();
            t.configure_sixel(true);
            write(query.substr(0,i));
            t.configure_sixel(false);
            write(query.substr(i));
            CHECK(replies==reply && (t.render_delay()!=0)==reply.empty());
            write("\033P=2s\033\\");
        }
    }
    t.configure_sixel(true);
    write("\033P7q#2");
    t.configure_sixel(false);
    t.configure_sixel(true);
    write("@\033\\");
    CHECK(!t.snapshot().cells[0].tile);
    write("\033P7q#2@\033\\");
    CHECK(t.snapshot().cells[0].tile);
    replies.clear();
    write("\033c\033[?1070$p\033[?1070l\033P7q#1;2;100;0;0@\033\\");
    write("\033P7q#1;2;0;100;0!99999~\033\\\033P7q#1@\033\\");
    CHECK(t.snapshot().cells[0].tile->pixels[0]==0xffff0000);
    write("\033[?1070s\033[?1070h\033P7q#1@\033\\");
    CHECK(t.snapshot().cells[0].tile->pixels[0]==0xff3333cc);
    write("\033[?1070r\033P7q#1@\033\\\033[?1070$p");
    CHECK(t.snapshot().cells[0].tile->pixels[0]==0xffff0000 && replies=="\033[?1070;1$y\033[?1070;2$y");
    uint32_t palette[16]={};
    palette[2]=0xabcdef;
    t.configure_sixel(true,palette,0x010203);
    write("\033[?1070l\033P7q#2;2;100;0;0@\033\\\033c\033P7q#2?@\033\\");
    auto tile=t.snapshot().cells[0].tile;
    CHECK(tile && tile->pixels[0]==0xff010203 && tile->pixels[1]==0xffabcdef);
    return 0;
}

static int screen_changes()
{
    termole::Terminal t(8,3);
    t.commit_size(2,3,false);
    auto write=[&](std::string_view s){ for (unsigned char c:s) t.input(c); };
    constexpr auto image="\033[H\033P7q#2!6~\033\\";
    write("main\033[?1049s\033[?1049h");
    write(image);
    auto bytes=t.snapshot().cells[0].tile->bytes;
    auto cost=bytes->load();
    CHECK(cost && t.alternate_screen());
    write("\033[?1049r");
    CHECK(!t.alternate_screen() && !bytes->load() && t.text().starts_with("main"));
    CHECK(t.snapshot().cursor_column==4 && t.snapshot().cursor_row==0);
    write("\033[?1049h");
    write(image);
    write("\033[Halt\033[?1049;2004h");
    CHECK(t.bracketed_paste() && t.text().starts_with("alt") && bytes->load());
    write("\033[?1049l");
    CHECK(!bytes->load());
    t.resize(12,5);
    write(image);
    CHECK(bytes->load()==cost);
    for (std::string mode:{"47","1047","1049"}) {
        write("\033[?"+mode+"h");
        write(image);
        write("\033[?47h");
        CHECK(t.alternate_screen() && bytes->load()==2*cost);
        write("\033[?"+mode+"l");
        CHECK(!t.alternate_screen() && bytes->load()==cost);
        CHECK(t.snapshot().cells[0].tile && t.snapshot().cells[0].tile->pixels[0]==0xffcc2121);
    }
    write("\033cmain\033[?47h\033[H\033]133;C\007stale\033]133;D\007\033P7q#2!6~\033\\\033[?47h");
    CHECK(bytes->load() && t.command_output()=="stale");
    write("\033[?47l");
    CHECK(!bytes->load());
    write("\033[?1047h");
    CHECK(t.command_output().empty() && t.text().find("stale")==std::string::npos && !bytes->load());
    write("\033[Hfresh\033[?1047h");
    CHECK(t.text().starts_with("fresh"));
    write("\033[?1047l");
    CHECK(t.text().starts_with("main"));

    t.resize(8,4);
    write("\033c");
    write(image);
    write("\033[1;2;1;2$z\033[88;2;3;2;3$x");
    {
        auto s=t.snapshot();
        for (unsigned i:{0,1,2,8,9,10}) {
            if (i==1 || i==10) CHECK(!s.cells[i].tile);
            else CHECK(s.cells[i].tile && s.cells[i].tile->pixels[0]==0xffcc2121);
        }
        CHECK(s.cells[10].character=='X');
    }
    write("\033[$z");
    CHECK(!bytes->load());
    write("\033ckeep\033P7q#1~\033\\");
    CHECK(bytes->load());
    write("\033[!p");
    CHECK(!bytes->load() && t.text().starts_with("keep"));

    // Reflow rebuilds wide character tails, but each one has its own pixels.
    write("\033c");
    t.input(U'中');
    write("\033[H\033P7q#1!2~#2!2~\033\\");
    t.resize(10,4);
    auto resized=t.snapshot();
    CHECK(resized.cells[0].tile && resized.cells[1].tile && resized.cells[1].continuation);
    CHECK(resized.cells[0].tile->pixels[0]==0xff3333cc && resized.cells[1].tile->pixels[0]==0xffcc2121);
    return 0;
}

static int snapshots()
{
    using termole::Terminal;
    Terminal large(128,64);
    large.commit_size(8,16,false);
    auto write=[](Terminal& t,std::string_view s){ for (unsigned char c:s) t.input(c); };
    write(large,"\033[?80h\033P7q\"1;1;1024;1024#2!1024~\033\\");
    auto first=large.snapshot();
    for (int i=0;i<128;i++) {
        auto frame=large.snapshot();
        size_t area=0;
        for (size_t j=0;j<frame.cells.size();j++) {
            auto& tile=frame.cells[j].tile;
            CHECK(tile && tile==first.cells[j].tile);
            area+=tile->pixels.size();
        }
        CHECK(area==1024*1024);
    }
    CHECK(first.cells[0].tile.use_count()==2);
    termole::Snapshot held;
    {
        Terminal t(8,4);
        t.commit_size(2,3,false);
        write(t,"\033[1;8H\033P7q#1;2;100;0;0!6~\033\\");
        held=t.snapshot();
        std::thread writer([&]{ write(t,"\033[1;8H\033[X\033c"); });
        bool ok=true;
        for (unsigned i:{7u,15u}) {
            auto& tile=held.cells[i].tile;
            ok=ok && tile && tile->width==2 && tile->height==3;
            if (tile) for (auto pixel:tile->pixels) ok=ok && pixel==0xffff0000;
        }
        writer.join();
        CHECK(ok && !t.snapshot().cells[7].tile);
    }
    CHECK(held.cells[7].tile.use_count()==1 && held.cells[7].tile->pixels[0]==0xffff0000);
    Terminal history(8,3);
    history.commit_size(2,3,false);
    write(history,"\033P7q#2!6~\033\\\r\n\r\n\033[2J");
    CHECK(!history.snapshot().cells[0].tile && history.snapshot(1).cells[0].tile);
    write(history,"\033[3J");
    CHECK(!history.snapshot(1).cells[0].tile && !history.scrollback_line_count());
    Terminal recycled(3,3,1);
    recycled.commit_size(2,3,false);
    write(recycled,"abc\033[S\033[H\033P7q#2!6~\033\\\033[S");
    auto image=recycled.snapshot(1);
    CHECK(image.cells[0].tile && image.cells[2].tile);
    write(recycled,"\033[H\033[2Kxyz\033[S");
    auto text=recycled.snapshot(1);
    CHECK(!text.cells[0].tile && !text.cells[2].tile && text.cells[0].character=='x');
    CHECK(image.cells[0].tile && image.cells[2].tile);
    return 0;
}

static int gamma_overflow()
{
    // A narrow glyph spills into the next cell at grid position (3,2).
    termole_frame_text extra;
    auto bytes=std::make_shared<termole::SixelTile::Budget>(0);
    auto tile=std::make_shared<termole::SixelTile>(bytes,2,2);
    tile->pixels={0xff123456,0,0xff112233,0xff445566};
    extra.tiles[11]=tile;
    termole_cell cells[12]{};
    termole_frame frame{};
    frame.columns=4;
    frame.rows=3;
    frame.cells=cells;
    frame.extended=&extra;
    auto& glyph=cells[10];
    glyph.codepoints[0]='a';
    glyph.width=glyph.codepoint_count=1;
    glyph.foreground=0xffffff;
    termole_font font{};
    font.width=10;
    font.height=20;
    font.placement.gamma_correct=true;
    font.glyph=[](void*,const termole_cell*) -> const uint32_t* {
        static uint32_t mask[400]={};
        mask[9]=mask[10]=mask[11]=mask[30]=128;
        return mask;
    };
    uint32_t pixels[40*60];
    render_cache cache{};
    auto render=[&](){
        uint32_t reference[40*60];
        return render_cached(&cache,pixels,40,60,&font,&frame,true) &&
               termole_render(reference,40,60,&font,&frame,true) &&
               std::equal(pixels,pixels+40*60,reference);
    };
    auto *edge=pixels+40*40+30;
    CHECK(render());
    CHECK(edge[-1]==0xbcbcbc && edge[1]==0xbcbcbc);
    CHECK(edge[0]!=edge[-1] && edge[40]!=edge[0] && edge[41]==0x445566);
    // Compare with the same coverage over opaque backgrounds at the glyph origin.
    cells[10].background=0x123456;
    auto expected=edge[0],second=edge[40];
    CHECK(render() && edge[-1]==expected);
    cells[10].background=0x112233;
    CHECK(render() && edge[-1]==second);
    cells[10].background=0;
    frame.cursor_visible=1;
    frame.cursor_column=3;
    frame.cursor_row=2;
    font.style.cursor_shape=3;
    font.style.has_cursor=true;
    font.style.cursor_color=0x123abc;
    CHECK(render() && edge[0]==0x123abc && edge[1]==0x123abc);
    frame.cursor_visible=0;
    cells[11].selected=1;
    font.style.has_selection_bg=true;
    font.style.selection_bg=0x00ff00;
    CHECK(render() && edge[0]==0x123456 && edge[1]==0x00ff00 &&
          edge[40]==0x112233 && edge[41]==0x445566);
    extra.tiles.clear();
    extra.tiles[7]=tile;
    CHECK(render() && edge[0]==0x00ff00 && edge[41]==0x00ff00);
    cells[11].selected=0;
    CHECK(render() && edge[0]==0xbcbcbc && edge[40]==0xbcbcbc);
    CHECK(cache.top==40 && cache.bottom==60);
    CHECK(render() && !cache.bottom);
    extra.tiles[11]=tile;
    CHECK(render() && cache.top==40 && cache.bottom==60);
    extra.tiles.erase(7);
    CHECK(render() && cache.top==20 && cache.bottom==40);
    auto replacement=std::make_shared<termole::SixelTile>(bytes,2,2);
    replacement->pixels[0]=0xff1234ab;
    extra.tiles[11]=replacement;
    CHECK(render() && cache.top==40 && cache.bottom==60);
    frame.extended=nullptr;
    extra.tiles.clear();
    replacement.reset();
    tile.reset();
    CHECK(bytes->load()==0);
    CHECK(render() && cache.top==40 && cache.bottom==60);
    render_cache_reset(&cache);
    return 0;
}

int main()
{
    CHECK(!gamma_overflow());
    CHECK(!screen_changes());
    CHECK(!snapshots());
    CHECK(!controls());
    CHECK(!interrupted_strings());
    CHECK(!cancelled_sixel());
    CHECK(!image_lifetime());
    termole_vt *vt=nullptr;
    CHECK(!termole_vt_create(10,4,&vt));
    auto feed=[&](std::string_view text) {
        for (char c:text) if (termole_vt_feed(vt,&c,1)) return false;
        return true;
    };
    const termole_frame *frame=nullptr;
    auto cursor=[&](int x,int y) {
        return !termole_vt_frame(vt,&frame) && frame->cursor_column==x && frame->cursor_row==y;
    };
    std::string replies;
    termole_vt_callbacks hooks{};
    hooks.userdata=&replies;
    hooks.write_pty=[](void *p,const void *bytes,size_t size) {
        static_cast<std::string*>(p)->append(static_cast<const char*>(bytes),size);
    };
    CHECK(!termole_vt_set_callbacks(vt,&hooks));
    CHECK(!termole_vt_resize_grid(vt,20,4,9,18));
    CHECK(feed("\033[3g\033P7q#2") && !termole_vt_resize_grid(vt,20,6,9,18));
    std::string payload(1024*1024,'$');
    CHECK(!termole_vt_feed(vt,payload.data(),payload.size()));
    CHECK(feed("!4~\033\\\033[H\t\033[6n") && cursor(8,0) && replies=="\033[1;9R");
    CHECK(frame->extended && frame->extended->tiles.at(0)->pixels.size()==24);
    CHECK(feed("\033c") && !termole_vt_resize_grid(vt,10,4,3,3));
    CHECK(feed("\033[2;3H" IMG) && cursor(2,2));
    CHECK(frame->extended && frame->extended->tiles.size()==6);
    auto held=termole::SessionFrame::copy(1,*frame);
    CHECK(feed("\033[?8452h\033[?80;8452s\033[?80h" IMG) && cursor(2,2));
    CHECK(frame->extended->tiles.count(0));
    CHECK(feed("\033[?8452l\033[?80;8452r\033[4;2H" IMG) && cursor(4,3));
    CHECK(frame->history_rows && feed("Z") && cursor(5,3));
    CHECK(feed("\033[1;9H" IMG) && cursor(9,1));
    CHECK(feed("\033cHEADER\033[4;1H\033P7;1q\"1;1;2;6#1@\033\\") && cursor(0,3));
    CHECK(!frame->history_rows && frame->extended->tiles.at(30)->height==1);
    CHECK(feed("\033P7;2q\"1;1;2;6#1@\033\\") && cursor(0,2) && frame->history_rows==1);
    CHECK(feed("\033c\033P7q#2~\030") && cursor(0,0) && !frame->extended);
    CHECK(feed(IMG "\033[1;2H\033[1X") && cursor(1,0));
    CHECK(frame->extended && !frame->extended->tiles.count(1) && frame->extended->tiles.count(11));
    CHECK(feed("\033[?1049h") && cursor(0,0) && !frame->extended);
    CHECK(feed(IMG "\033[2J") && cursor(0,1) && !frame->extended);
    CHECK(feed(IMG "\033[?1049l") && cursor(1,0) && frame->extended->tiles.size()==5);
    CHECK(feed("\033[?1049h") && cursor(0,0) && !frame->extended);
    CHECK(feed("\033c") && cursor(0,0) && !frame->extended);
    CHECK(!termole_vt_resize_grid(vt,12,10,3,6));
    CHECK(feed("\033[?8452h\033P7;1q\"3;2;0;0#1!4@--\033\\") && cursor(3,5));
    CHECK(feed("\033P7;1q\"1;1;0;0#1@$\033\\") && cursor(4,5));
    CHECK(feed("\033c") && !termole_vt_resize_grid(vt,12,6,3,3));
    CHECK(feed("HEADER\033[6;1HFOOTER\033[2;5r\033[5;3H\033[20h" IMG) && cursor(2,4));
    CHECK(!frame->history_rows && frame->extended->tiles.count(38));
    CHECK(frame->cells[0].codepoints[0]=='H' && frame->cells[60].codepoints[0]=='F');
    CHECK(feed("\033[r\033[2;2H\033P7q\"1;1;3;9#1!3@\033\\") && cursor(1,1));
    CHECK(feed("\033P7q\"33;1;1;6#1~\033\\") && cursor(1,5) && frame->history_rows);
    termole_vt_free(vt);

    auto view=held.view();
    termole_font font{};
    font.glyph=[](void*,const termole_cell*) -> const uint32_t* { return nullptr; };
    font.width=font.height=3;
    font.style.pad_x=font.style.pad_y=1;
    uint32_t pixels[32*14]={};
    CHECK(termole_render(pixels,32,14,&font,&view,false));
    for (int y=0;y<14;y++) for (int x=0;x<32;x++) {
        bool inside=x>=7 && x<14 && y>=4 && y<10;
        CHECK((pixels[y*32+x]==0xcc2121)==inside);
    }
    return 0;
}
