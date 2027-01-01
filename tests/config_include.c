#include "host.h"
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "check.h"

static bool save(const char *name, const char *text)
{
    FILE *f = fopen(name, "wb");
    if (!f) return false;
    int written = fputs(text, f);
    return fclose(f) == 0 && written >= 0;
}

int config_include(int argc,char **argv)
{
    startup_config cfg = {0};
    CHECK(config_lua_text("return {  }",&cfg) && cfg.double_click_maximize);
    for (unsigned i=0;i<3;i++) CHECK(cfg.frame_colors[i]==UINT32_MAX);
    CHECK(cfg.decorations==FRAME_SERVER && !cfg.layout.hide_maximized);
    unsigned default_border=cfg.layout.border.width;
    CHECK(config_lua_text("return { csd = { border_width = 3 } }",&cfg));
    CHECK(cfg.layout.border.width==3 && cfg.layout.border.width!=default_border);
    CHECK(config_lua_text("return { csd = { preferred = 'client', hide_when_maximized = true } }",&cfg));
    CHECK(cfg.decorations==FRAME_CLIENT && cfg.layout.hide_maximized);
    CHECK(config_lua_text("return { csd = { preferred = 'none' } }",&cfg) && cfg.decorations==FRAME_NONE);
    CHECK(config_lua_text("return { csd = { size = 0, button_width = 21, button_close_color = 'fe2345' } }",&cfg));
    CHECK(cfg.layout.custom_caption && !cfg.layout.caption && cfg.layout.button==21 && cfg.button_colors[2]==0x4523fe);
    CHECK(!config_lua_text("return { csd = { size = -1 } }",&cfg));
    CHECK(!config_lua_text("return { csd = { button_width = 2.5 } }",&cfg));
    CHECK(!config_lua_text("return { csd = { button_minimize_color = 'xxx' } }",&cfg));
    CHECK(!config_lua_text("return { csd = { font = 'Consolas,,Segoe UI' } }",&cfg));
    CHECK(config_lua_text("return { csd = { font = 'Missing:size=20, Segoe UI:pixelsize=60:weight=bold' } }",&cfg));
    termole_face_list caption=cfg.caption_font;
    CHECK(cfg.layout.custom_caption && cfg.layout.caption==26 && !caption.faces[0].points && !caption.faces[1].pixels);
    CHECK(config_lua_text("return { csd = { font = 'Missing:pixelsize=12, Segoe UI:size=10:weight=bold' } }",&cfg));
    CHECK(!memcmp(&caption,&cfg.caption_font,sizeof caption));
    CHECK(config_lua_text("return { csd = { font = 'Missing:pixelsize=12, Segoe UI:size=10:weight=regular' } }",&cfg));
    CHECK(memcmp(&caption,&cfg.caption_font,sizeof caption));
    CHECK(!config_lua_text("return { csd = { preferred = 'other' } }",&cfg));
    CHECK(!config_lua_text("return { csd = { hide_when_maximized = 'yes' } }",&cfg));
    CHECK(config_lua_text("return { csd = { color = '123456', button_color = 'abcdef', border_color = '112233', double_click_to_maximize = false } }",&cfg));
    CHECK(!cfg.double_click_maximize && cfg.frame_colors[0]==0x563412 &&
          cfg.frame_colors[1]==0xefcdab && cfg.frame_colors[2]==0x332211);
    CHECK(!config_lua_text("return { csd = { color = 'ffffff00' } }",&cfg));
    CHECK(!config_lua_text("return { csd = { double_click_to_maximize = 0 } }",&cfg));
    CHECK(!config_lua_text("return { csd = { double_click_to_maximize = 'false' } }",&cfg));
#ifdef _WIN32
#define PATH_ARG(s) L##s
#define LAST_COMPONENT(s) (wcsrchr(s,L'\\')+1)
#define SAME_PATH(a,b) (!wcscmp(a,b))
#else
#define PATH_ARG(s) s
#define LAST_COMPONENT(s) (strrchr(s,'/')+1)
#define SAME_PATH(a,b) (!strcmp(a,b))
#endif
    CHECK(save("src/decisions.lua","return { tui = { paste = 'child.lua', primary = '授权.lua', url = 'link.lua', command = 'command.lua', launcher = 'launcher.lua', clipboard = 'clip.lua' } }"));
    CHECK(save("decisions.lua","return { main = { include = '~/src/decisions.lua' }, tui = { paste = 'parent.lua' } }"));
    CHECK(config_load(PATH_ARG("decisions.lua"),&cfg));
    CHECK(SAME_PATH(LAST_COMPONENT(cfg.confirmations[CONFIRM_PASTE]),PATH_ARG("parent.lua")));
    CHECK(SAME_PATH(LAST_COMPONENT(cfg.confirmations[CONFIRM_URL]),PATH_ARG("link.lua")));
    CHECK(SAME_PATH(LAST_COMPONENT(cfg.confirmations[CONFIRM_COMMAND]),PATH_ARG("command.lua")));
    CHECK(SAME_PATH(LAST_COMPONENT(cfg.confirmations[CONFIRM_LAUNCHER]),PATH_ARG("launcher.lua")));
    CHECK(SAME_PATH(LAST_COMPONENT(cfg.confirmations[CONFIRM_CLIPBOARD]),PATH_ARG("clip.lua")));
#ifdef _WIN32
    CHECK(wcsstr(cfg.confirmations[CONFIRM_PRIMARY],L"\\src\\授权.lua"));
#else
    CHECK(strstr(cfg.confirmations[CONFIRM_PRIMARY],"/src/授权.lua"));
#endif
    const char *bad_paths[]={"paste=''","url=42","unknown='test.lua'","primary={'test.lua'}"};
    for (size_t i=0;i<sizeof bad_paths/sizeof *bad_paths;i++) {
        char bad[128];
        snprintf(bad,sizeof bad,"return {tui={%s}}",bad_paths[i]);
        CHECK(save("bad-dialog.lua",bad));
        CHECK(!config_load(PATH_ARG("bad-dialog.lua"),&cfg));
        CHECK(SAME_PATH(LAST_COMPONENT(cfg.confirmations[CONFIRM_PASTE]),PATH_ARG("parent.lua")));
    }
    CHECK(!config_lua_text("return { tui = { paste = 'without-a-file.lua' } }",&cfg));
    CHECK(save("delay.lua","return { tweak = { delayed_render_lower = 9000000, delayed_render_upper = 10000000 } }"));
    const config_char *effects[]={PATH_ARG("colors-light.alpha=0.75"),PATH_ARG("colors-dark.alpha=0.5"),
                                  PATH_ARG("colors-light.blur=yes"),PATH_ARG("colors-light.flash-alpha=0.25")};
    CHECK(config_prepare_options((config_source){.path=PATH_ARG("delay.lua")},NULL,NULL,&cfg,NULL,NULL,effects,4));
    CHECK(!cfg.light && background_opacity(cfg.effect,NULL)==0.5f && !cfg.effect.blur && !cfg.flash.has_alpha);
    config_set_theme(&cfg,true);
    CHECK(background_opacity(cfg.effect,NULL)==0.75f && cfg.effect.blur && cfg.flash.alpha==0.25f);
    const config_char *delays[]={PATH_ARG("tweak.delayed-render-upper=9000000"),
        PATH_ARG("tweak.delayed-render-upper=0"),PATH_ARG("tweak.delayed-render-lower=0")};
    CHECK(config_prepare(PATH_ARG("delay.lua"),NULL,&cfg));
    CHECK(!config_prepare_options((config_source){.path=PATH_ARG("delay.lua")},NULL,&cfg,&cfg,NULL,NULL,delays,1));
    CHECK(cfg.render_upper_ns==10000000 && cfg.render_lower_ns==9000000);
    CHECK(config_prepare_options((config_source){.path=PATH_ARG("delay.lua")},NULL,NULL,&cfg,NULL,NULL,delays,2));
    CHECK(!cfg.render_upper_ns && cfg.render_lower_ns==9000000);
    CHECK(config_prepare_options((config_source){.path=PATH_ARG("delay.lua")},NULL,NULL,&cfg,NULL,NULL,delays,3));
    CHECK(!cfg.render_upper_ns && !cfg.render_lower_ns);
    const config_char *file_path=PATH_ARG("directory-base.lua"),*script=PATH_ARG("directory.lua");
    CHECK(config_prepare(file_path,NULL,&cfg) && cfg.has_directory);
    CHECK(SAME_PATH(LAST_COMPONENT(cfg.directory),PATH_ARG("src")));
    CHECK(config_prepare(script,NULL,&cfg));
    CHECK(SAME_PATH(LAST_COMPONENT(cfg.directory),PATH_ARG("tests")));
    CHECK(config_prepare_live(script,PATH_ARG("工作 目录"),NULL,&cfg,NULL,NULL));
    CHECK(SAME_PATH(LAST_COMPONENT(cfg.directory),PATH_ARG("工作 目录")));
    CHECK(!config_prepare_live(script,file_path,NULL,&cfg,NULL,NULL));
    CHECK(config_prepare_live(script,PATH_ARG("工作 目录"),&cfg,&cfg,NULL,NULL));
    CHECK(SAME_PATH(LAST_COMPONENT(cfg.directory),PATH_ARG("工作 目录")));
    CHECK(save("missing-dir.lua","return { main = { working_directory = 'no-such-directory' } }"));
    CHECK(!config_prepare(PATH_ARG("missing-dir.lua"),NULL,&cfg));
    CHECK(save("fixed-dir.lua","return {include='~/missing-dir.lua', working_directory='tests'}"));
    CHECK(config_prepare(PATH_ARG("fixed-dir.lua"),NULL,&cfg));
    CHECK(SAME_PATH(LAST_COMPONENT(cfg.directory),PATH_ARG("tests")));
    CHECK(save("callbacks.lua",
        "local t=require('termen') "
        "t.on('ready',function() t.set('csd.size',31) t.set('main.title','updated') end) "
        "t.on('blur',function() t.set('main.working-directory','startup') end) "
        "t.on('focus',function() t.set('main.working-directory','tests') end) "
        "return {include='~/directory-base.lua',csd={font='Segoe UI:weight=bold, Consolas'}}"));
    script_host *host=NULL;
    const script_io io={0};
#ifdef _WIN32
    CHECK(!_mkdir("startup"));
#else
    CHECK(!mkdir("startup",0700));
#endif
    CHECK(config_prepare_live(PATH_ARG("callbacks.lua"),PATH_ARG("startup"),NULL,&cfg,NULL,&host));
    script_bind(host,&cfg);
#ifdef _WIN32
    CHECK(!_rmdir("startup"));
#else
    CHECK(!rmdir("startup"));
#endif
    CHECK(script_queue(host,"ready",80,24));
    script_tick(host,&io);
    CHECK(script_take(host,&cfg)==SCRIPT_SETTINGS && !strcmp(cfg.title,"updated"));
    CHECK(cfg.layout.caption==31 && !strcmp(cfg.caption_font.names,"Segoe UI,Consolas"));
    CHECK(cfg.caption_font.faces[0].weight==700);
    CHECK(SAME_PATH(LAST_COMPONENT(cfg.directory),PATH_ARG("startup")));
    CHECK(script_queue(host,"blur",80,24));
    script_tick(host,&io);
    CHECK(script_take(host,&cfg)==SCRIPT_NONE);
    CHECK(script_queue(host,"focus",80,24));
    script_tick(host,&io);
    CHECK(script_take(host,&cfg)==SCRIPT_SETTINGS && SAME_PATH(LAST_COMPONENT(cfg.directory),PATH_ARG("tests")));
    script_close(host);
    CHECK(cfg.layout.caption==31 && !strcmp(cfg.caption_font.names,"Segoe UI,Consolas"));
    CHECK(cfg.caption_font.faces[0].weight==700);
    CHECK(save("leaf.lua", "return { main = { title = 'base', locked_title = true }, colors = { background = '010203', foreground = 'abcdef' } }"));
    CHECK(save("one.lua", "return { main = { include = '~/leaf.lua' }, colors = { background = 'ffffff' } }"));
    CHECK(save("two.lua", "return { colors = { background = '443322' } }"));
    CHECK(config_lua_text("return { colors = { foreground = '123456' }, main = { include = { '~/one.lua', '~/two.lua' } } }", &cfg));
    CHECK(cfg.foreground == 0x123456 && cfg.background == 0x443322 && !strcmp(cfg.title, "base"));
    CHECK(config_lua_text("return { main = { include = { '~/leaf.lua', '~/leaf.lua' } } }", &cfg));
    CHECK(cfg.background == 0x010203 && cfg.locked_title);
    CHECK(!config_lua_text("return { main = { locked_title = 'true' } }", &cfg));
    CHECK(!config_lua_text("return { main = { include = 'leaf.lua' } }", &cfg));
    CHECK(!config_lua_text("return { main = { include = { '~/leaf.lua', 1 } } }", &cfg));
    CHECK(save("cycle.lua", "return { main = { include = '~/cycle.lua' } }"));
    CHECK(!config_lua_text("return { main = { include = '~/cycle.lua' } }", &cfg));
    CHECK(save("bad.lua", "return { main = { title = 'broken', unknown = 'x' } }"));
    CHECK(!config_assign(&cfg, "main", "include", "~/bad.lua"));
    CHECK(!strcmp(cfg.title, "base"));
    CHECK(config_assign(&cfg, "main", "include", "~/two.lua"));
    CHECK(cfg.background == 0x443322 && cfg.foreground == 0xabcdef);
    char imports[4096] = "return {include={";
    for (int i = 0; i < 127; ++i) strcat(imports, "'~/leaf.lua',");
    size_t end = strlen(imports);
    strcat(imports, "}}");
    CHECK(config_lua_text(imports, &cfg));
    strcpy(imports + end, "'~/leaf.lua'}}");
    CHECK(!config_lua_text(imports, &cfg));
    for (int i = 1; i <= 15; ++i) {
        char file[32], text[128];
        snprintf(file, sizeof file, "level%d.lua", i);
        snprintf(text, sizeof text, "return { main = { include = '~/level%d.lua' } }", i - 1);
        CHECK(save(file, text));
    }
    CHECK(save("level0.lua", "return { main = { title = 'deep' } }"));
    CHECK(config_lua_text("return { main = { include = '~/level14.lua' } }", &cfg));
    CHECK(!config_lua_text("return { main = { include = '~/level15.lua' } }", &cfg));
    CHECK(!strcmp(cfg.title, "deep"));
    CHECK(save("second.lua","return { environment = { FROM = 'second' }, scrollback = { multiplier = 7 } }"));
    CHECK(save("invalid-layer.lua","return { environment = { FROM = 'bad' }, main = { unknown = true } }"));
    const char sources[]="SOURCE=base\0SOURCE=second\0SOURCE=base\0SOURCE=second";
    CHECK(save("merge-base.lua","return { environment = { SOURCE = 'base' }, colors = { foreground = 'abcdef' } }"));
    CHECK(save("merge-one.lua","return { main = { include = '~/merge-base.lua' }, colors = { background = 'ffffff' } }"));
    CHECK(save("merge-two.lua","return { environment = { SOURCE = 'second' }, colors = { background = 'aaffee' } }"));
    CHECK(save("merge-root.lua","return { colors = { foreground = '123456' }, main = { include = { '~/merge-one.lua', '~/merge-two.lua' }, initial_window_size_pixels = '700x500' } }"));
    CHECK(config_prepare(PATH_ARG("merge-root.lua"),NULL,&cfg));
    CHECK(cfg.client_width==700 && cfg.client_height==500 && cfg.background==0xaaffee &&
          cfg.foreground==0x123456 && cfg.child_env_count==2 &&
          !memcmp(cfg.child_env,sources,sizeof("SOURCE=base\0SOURCE=second")));
    CHECK(save("merge-bad.lua","return { environment = { SOURCE = 'leak' }, colors = { background = 'invalid' } }"));
    CHECK(save("merge.lua","local t=require('termen') t.set('main.include','~/merge-root.lua') "
               "t.set('main.include','~/merge-base.lua') "
               "assert(not pcall(t.set,'main.include','~/merge-bad.lua')) "
               "return {colors={background='443322'}}"));
    const config_char *size_override[]={PATH_ARG("main.initial-window-size-chars=44x12")};
    CHECK(config_prepare_options((config_source){.path=PATH_ARG("merge.lua")},NULL,NULL,
                                 &cfg,NULL,NULL,size_override,1));
    CHECK(!cfg.client_width && !cfg.client_height && cfg.columns==44 && cfg.rows==12 &&
          cfg.background==0x443322 && cfg.foreground==0xabcdef && cfg.child_env_count==3 &&
          !memcmp(cfg.child_env,sources,sizeof("SOURCE=base\0SOURCE=second\0SOURCE=base")));
    CHECK(save("merge-one.lua","return { main = { include = '~/merge-root.lua' } }"));
    CHECK(!config_assign(&cfg,"main","include","~/merge-root.lua"));
    CHECK(cfg.background==0x443322 && cfg.child_env_count==3 &&
          !memcmp(cfg.child_env,sources,sizeof("SOURCE=base\0SOURCE=second\0SOURCE=base")));
    CHECK(config_assign(&cfg,"main","include","~/merge-two.lua"));
    CHECK(cfg.background==0xaaffee && cfg.child_env_count==4 &&
          !memcmp(cfg.child_env,sources,sizeof sources));
    CHECK(save("blank.lua","return {  }"));
    CHECK(save("opacity.lua",
        "local t=require('termen') t.set('colors.alpha',0.125) "
        "for _,bad in ipairs({-0.1,1.1,0/0,math.huge,'0.5',true}) do "
        "assert(not pcall(t.set,'colors.alpha',bad)) end "
        "return {colors={alpha_mode='all',blur=true,flash_alpha=0.75}}"));
    CHECK(config_prepare(PATH_ARG("opacity.lua"),NULL,&cfg));
    CHECK(background_opacity(cfg.effect,NULL)==0.125f && cfg.effect.mode==ALPHA_ALL &&
          cfg.effect.blur && cfg.flash.alpha==0.75f);
    CHECK(save("layers.lua",
        "local t=require('termen') local base,second,bad='~/基本.lua','~/second.lua','~/invalid-layer.lua' "
        "t.set('main.include',{}) t.set('main.include',{base,second}) "
        "t.on('ready',function() local many={} for i=1,129 do many[i]=base end "
        "for _,paths in ipairs({{base,bad},{base,42},{base,'relative.lua'},many}) do "
        "assert(not pcall(t.set,'main.include',paths)) end t.set('main.title','kept') end) return {}"));
    host=NULL;
    CHECK(config_prepare_live(PATH_ARG("layers.lua"),NULL,NULL,&cfg,NULL,&host));
    CHECK(cfg.scroll_multiplier==7 && cfg.child_env_count==2 && !strcmp(cfg.child_env+sizeof("FROM=base"),"FROM=second"));
    script_bind(host,&cfg);
    CHECK(script_queue(host,"ready",80,24));
    script_tick(host,&io);
    CHECK(script_take(host,&cfg)==SCRIPT_SETTINGS && !strcmp(cfg.title,"kept"));
    CHECK(cfg.scroll_multiplier==7 && cfg.child_env_count==2 && !strcmp(cfg.child_env+sizeof("FROM=base"),"FROM=second"));
    script_close(host);
    const config_char *layers[]={PATH_ARG("main.include=['~/second.lua','~/基本.lua']")};
    CHECK(config_prepare_options((config_source){.path=PATH_ARG("blank.lua")},NULL,NULL,&cfg,NULL,NULL,layers,1));
    CHECK(cfg.scroll_multiplier==3 && cfg.child_env_count==2 && !strcmp(cfg.child_env+sizeof("FROM=second"),"FROM=base"));
    CHECK(save("override.lua","return { main = { title = 'file', locked_title = false } }"));
    CHECK(save("override-script.lua","return {include='~/override.lua',title='script'}"));
    const config_char *items[]={
        PATH_ARG("include=['~/leaf.lua']"), PATH_ARG("title=12345"), PATH_ARG("locked-title=YeS"),
        PATH_ARG("scrollback.lines=42"), PATH_ARG("colors.foreground=123456"),
        PATH_ARG("colors-light.background=abc123"), PATH_ARG("environment.VALUE=one=two"),
        PATH_ARG("main.title=中文 = final")
    };
    CHECK(config_prepare_options((config_source){.path=PATH_ARG("override-script.lua")},NULL,NULL,
                                 &cfg,NULL,NULL,items,sizeof items/sizeof items[0]));
    CHECK(!strcmp(cfg.title,"中文 = final") && cfg.locked_title && cfg.scrollback_lines==42);
    CHECK(cfg.foreground==0x123456 && cfg.inactive.background==0xabc123);
    CHECK(!strcmp(cfg.child_env,"VALUE=one=two"));
    CHECK(save("override.lua","return { main = { title = 'changed', locked_title = false } }"));
    CHECK(config_prepare(PATH_ARG("override-script.lua"),&cfg,&cfg));
    CHECK(!strcmp(cfg.title,"中文 = final") && cfg.locked_title && cfg.override_count==8);
    const config_char *bad[]={PATH_ARG("title=changed"),PATH_ARG("scrollback.lines=-1")};
    CHECK(!config_prepare_options((config_source){.path=PATH_ARG("override.lua")},NULL,NULL,&cfg,NULL,NULL,bad,2));
    CHECK(!strcmp(cfg.title,"中文 = final"));
    CHECK(save("groups.lua","return { key_bindings = { pipe_selected = { '[file] F1', '[file2] F2' } } }"));
    CHECK(save("keys.lua","local t=require('termen') t.set('main.include','~/groups.lua') "
          "t.set('key-bindings.pipe-selected',{'[script] F3','[script2] F4'}) "
          "assert(not pcall(t.set,'key-bindings.pipe-selected',{'[bad] F1','[bad2] F1'})) return {}"));
    CHECK(config_prepare(PATH_ARG("keys.lua"),NULL,&cfg));
    CHECK(!termole_shortcut(&cfg.shortcuts,112,0));
    unsigned action=termole_shortcut(&cfg.shortcuts,115,0);
    CHECK(termole_pipe_action(action) && !strcmp(config_pipe_command(&cfg,action),"script2"));
    const config_char *groups[]={PATH_ARG("key-bindings.pipe-selected=['[one] F5','[two] F6']")};
    CHECK(config_prepare_options((config_source){.path=PATH_ARG("keys.lua")},NULL,NULL,
                                 &cfg,NULL,NULL,groups,1));
    CHECK(config_prepare(PATH_ARG("keys.lua"),&cfg,&cfg));
    CHECK(!termole_shortcut(&cfg.shortcuts,115,0));
    action=termole_shortcut(&cfg.shortcuts,117,0);
    CHECK(termole_pipe_action(action) && !strcmp(config_pipe_command(&cfg,action),"two"));
    const config_char *injected[]={PATH_ARG("key-bindings.pipe-selected=['[one] F5']\nother=['[two] F6']")};
    CHECK(!config_prepare_options((config_source){.path=PATH_ARG("groups.lua")},NULL,NULL,&cfg,NULL,NULL,injected,1));
    CHECK(save("mouse.lua","local t=require('termen') t.set('main.include','~/groups.lua') "
          "t.set('mouse-bindings.pipe-selected',{'[left] BTN_SIDE','[right] BTN_EXTRA'}) "
          "assert(not pcall(t.set,'mouse-bindings.pipe-selected',{'[bad] BTN_SIDE','[bad2] BTN_SIDE'})) return {}"));
    CHECK(config_prepare(PATH_ARG("mouse.lua"),NULL,&cfg));
    action=mouse_lookup(&cfg.mouse,129,0,1);
    CHECK(termole_pipe_action(action) && !strcmp(config_pipe_command(&cfg,action),"right"));
    const config_char *mouse[]={PATH_ARG("mouse-bindings.pipe-selected=['[new] Alt+BTN_SIDE']")};
    CHECK(config_prepare_options((config_source){.path=PATH_ARG("mouse.lua")},NULL,NULL,&cfg,NULL,NULL,mouse,1));
    CHECK(!mouse_lookup(&cfg.mouse,129,0,1));
    action=mouse_lookup(&cfg.mouse,128,2,1);
    CHECK(termole_pipe_action(action) && !strcmp(config_pipe_command(&cfg,action),"new"));
    action=termole_shortcut(&cfg.shortcuts,112,0);
    CHECK(termole_pipe_action(action) && !strcmp(config_pipe_command(&cfg,action),"file"));
    return 0;
}
