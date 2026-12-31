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
    CHECK(config_read_text("[csd]",&cfg) && cfg.double_click_maximize);
    for (unsigned i=0;i<3;i++) CHECK(cfg.frame_colors[i]==UINT32_MAX);
    CHECK(cfg.decorations==FRAME_SERVER && !cfg.layout.hide_maximized);
    unsigned default_border=cfg.layout.border.width;
    CHECK(config_read_text("[csd]\nborder-width=3",&cfg));
    CHECK(cfg.layout.border.width==3 && cfg.layout.border.width!=default_border);
    CHECK(config_read_text("[csd]\npreferred='client'\nhide-when-maximized=true",&cfg));
    CHECK(cfg.decorations==FRAME_CLIENT && cfg.layout.hide_maximized);
    CHECK(config_read_text("[csd]\npreferred='none'",&cfg) && cfg.decorations==FRAME_NONE);
    CHECK(config_read_text("[csd]\nsize=0\nbutton-width=21\nbutton-close-color='fe2345'",&cfg));
    CHECK(cfg.layout.custom_caption && !cfg.layout.caption && cfg.layout.button==21 && cfg.button_colors[2]==0x4523fe);
    CHECK(!config_read_text("[csd]\nsize=-1",&cfg));
    CHECK(!config_read_text("[csd]\nbutton-width=2.5",&cfg));
    CHECK(!config_read_text("[csd]\nbutton-minimize-color='xxx'",&cfg));
    CHECK(!config_read_text("[csd]\nfont='Consolas,,Segoe UI'",&cfg));
    CHECK(config_read_text("[csd]\nfont='Missing:size=20, Segoe UI:pixelsize=60:weight=bold'",&cfg));
    termole_face_list caption=cfg.caption_font;
    CHECK(cfg.layout.custom_caption && cfg.layout.caption==26 && !caption.faces[0].points && !caption.faces[1].pixels);
    CHECK(config_read_text("[csd]\nfont='Missing:pixelsize=12, Segoe UI:size=10:weight=bold'",&cfg));
    CHECK(!memcmp(&caption,&cfg.caption_font,sizeof caption));
    CHECK(config_read_text("[csd]\nfont='Missing:pixelsize=12, Segoe UI:size=10:weight=regular'",&cfg));
    CHECK(memcmp(&caption,&cfg.caption_font,sizeof caption));
    CHECK(!config_read_text("[csd]\npreferred='other'",&cfg));
    CHECK(!config_read_text("[csd]\nhide-when-maximized='yes'",&cfg));
    CHECK(config_read_text("[csd]\ncolor='123456'\nbutton-color='abcdef'\nborder-color='112233'\ndouble-click-to-maximize=false",&cfg));
    CHECK(!cfg.double_click_maximize && cfg.frame_colors[0]==0x563412 &&
          cfg.frame_colors[1]==0xefcdab && cfg.frame_colors[2]==0x332211);
    CHECK(!config_read_text("[csd]\ncolor='ffffff00'",&cfg));
    CHECK(!config_read_text("[csd]\ndouble-click-to-maximize=0",&cfg));
    CHECK(!config_read_text("[csd]\ndouble-click-to-maximize='false'",&cfg));
#ifdef _WIN32
#define PATH_ARG(s) L##s
#define LAST_COMPONENT(s) (wcsrchr(s,L'\\')+1)
#define SAME_PATH(a,b) (!wcscmp(a,b))
#else
#define PATH_ARG(s) s
#define LAST_COMPONENT(s) (strrchr(s,'/')+1)
#define SAME_PATH(a,b) (!strcmp(a,b))
#endif
    CHECK(save("src/decisions.toml","[tui]\npaste='child.js'\nprimary='授权.js'\n"
               "url='link.js'\ncommand='command.js'\nlauncher='launcher.js'\nclipboard='clip.js'"));
    CHECK(save("decisions.toml","[main]\ninclude='~/src/decisions.toml'\n[tui]\npaste='parent.js'"));
    CHECK(config_load(PATH_ARG("decisions.toml"),&cfg));
    CHECK(SAME_PATH(LAST_COMPONENT(cfg.confirmations[CONFIRM_PASTE]),PATH_ARG("parent.js")));
    CHECK(SAME_PATH(LAST_COMPONENT(cfg.confirmations[CONFIRM_URL]),PATH_ARG("link.js")));
    CHECK(SAME_PATH(LAST_COMPONENT(cfg.confirmations[CONFIRM_COMMAND]),PATH_ARG("command.js")));
    CHECK(SAME_PATH(LAST_COMPONENT(cfg.confirmations[CONFIRM_LAUNCHER]),PATH_ARG("launcher.js")));
    CHECK(SAME_PATH(LAST_COMPONENT(cfg.confirmations[CONFIRM_CLIPBOARD]),PATH_ARG("clip.js")));
#ifdef _WIN32
    CHECK(wcsstr(cfg.confirmations[CONFIRM_PRIMARY],L"\\src\\授权.js"));
#else
    CHECK(strstr(cfg.confirmations[CONFIRM_PRIMARY],"/src/授权.js"));
#endif
    const char *bad_paths[]={"paste=''","url=42","unknown='test.js'","primary=['test.js']"};
    for (size_t i=0;i<sizeof bad_paths/sizeof *bad_paths;i++) {
        char bad[128];
        snprintf(bad,sizeof bad,"[tui]\n%s",bad_paths[i]);
        CHECK(save("bad-dialog.toml",bad));
        CHECK(!config_load(PATH_ARG("bad-dialog.toml"),&cfg));
        CHECK(SAME_PATH(LAST_COMPONENT(cfg.confirmations[CONFIRM_PASTE]),PATH_ARG("parent.js")));
    }
    CHECK(!config_read_text("[tui]\npaste='without-a-file.js'",&cfg));
    CHECK(save("delay.toml","[tweak]\ndelayed-render-lower=9000000\ndelayed-render-upper=10000000"));
    const config_char *effects[]={PATH_ARG("colors-light.alpha=0.75"),PATH_ARG("colors-dark.alpha=0.5"),
                                  PATH_ARG("colors-light.blur=yes"),PATH_ARG("colors-light.flash-alpha=0.25")};
    CHECK(config_prepare_options((config_source){.path=PATH_ARG("delay.toml")},NULL,NULL,NULL,&cfg,NULL,NULL,effects,4));
    CHECK(!cfg.light && background_opacity(cfg.effect,NULL)==0.5f && !cfg.effect.blur && !cfg.flash.has_alpha);
    config_set_theme(&cfg,true);
    CHECK(background_opacity(cfg.effect,NULL)==0.75f && cfg.effect.blur && cfg.flash.alpha==0.25f);
    const config_char *delays[]={PATH_ARG("tweak.delayed-render-upper=9000000"),
        PATH_ARG("tweak.delayed-render-upper=0"),PATH_ARG("tweak.delayed-render-lower=0")};
    CHECK(config_prepare(PATH_ARG("delay.toml"),NULL,NULL,&cfg));
    CHECK(!config_prepare_options((config_source){.path=PATH_ARG("delay.toml")},NULL,NULL,&cfg,&cfg,NULL,NULL,delays,1));
    CHECK(cfg.render_upper_ns==10000000 && cfg.render_lower_ns==9000000);
    CHECK(config_prepare_options((config_source){.path=PATH_ARG("delay.toml")},NULL,NULL,NULL,&cfg,NULL,NULL,delays,2));
    CHECK(!cfg.render_upper_ns && cfg.render_lower_ns==9000000);
    CHECK(config_prepare_options((config_source){.path=PATH_ARG("delay.toml")},NULL,NULL,NULL,&cfg,NULL,NULL,delays,3));
    CHECK(!cfg.render_upper_ns && !cfg.render_lower_ns);
    const config_char *file_path=PATH_ARG("directory.toml"),*script=PATH_ARG("directory.js");
    CHECK(config_prepare(file_path,NULL,NULL,&cfg) && cfg.has_directory);
    CHECK(SAME_PATH(LAST_COMPONENT(cfg.directory),PATH_ARG("src")));
    CHECK(config_prepare(file_path,script,NULL,&cfg));
    CHECK(SAME_PATH(LAST_COMPONENT(cfg.directory),PATH_ARG("tests")));
    CHECK(config_prepare_live(file_path,script,PATH_ARG("工作 目录"),NULL,&cfg,NULL,NULL));
    CHECK(SAME_PATH(LAST_COMPONENT(cfg.directory),PATH_ARG("工作 目录")));
    CHECK(!config_prepare_live(file_path,script,file_path,NULL,&cfg,NULL,NULL));
    CHECK(config_prepare_live(file_path,script,PATH_ARG("工作 目录"),&cfg,&cfg,NULL,NULL));
    CHECK(SAME_PATH(LAST_COMPONENT(cfg.directory),PATH_ARG("工作 目录")));
    CHECK(save("missing-dir.toml","[main]\nworking-directory='no-such-directory'"));
    CHECK(!config_prepare(PATH_ARG("missing-dir.toml"),NULL,NULL,&cfg));
    CHECK(config_prepare(PATH_ARG("missing-dir.toml"),script,NULL,&cfg));
    CHECK(SAME_PATH(LAST_COMPONENT(cfg.directory),PATH_ARG("tests")));
    CHECK(save("callbacks.js",
        "termen.set('csd.font','Segoe UI:weight=bold, Consolas');"
        "termen.on('ready',()=>{termen.set('csd.size',31);termen.set('main.title','updated');});"
        "termen.on('blur',()=>termen.set('main.working-directory','startup'));"
        "termen.on('focus',()=>termen.set('main.working-directory','tests'));"));
    script_host *host=NULL;
    const script_io io={0};
#ifdef _WIN32
    CHECK(!_mkdir("startup"));
#else
    CHECK(!mkdir("startup",0700));
#endif
    CHECK(config_prepare_live(file_path,PATH_ARG("callbacks.js"),PATH_ARG("startup"),NULL,&cfg,NULL,&host));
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
    CHECK(save("leaf.toml", "[main]\ntitle='base'\nlocked-title=true\n[colors]\nbackground='010203'\nforeground='abcdef'"));
    CHECK(save("one.toml", "[main]\ninclude='~/leaf.toml'\n[colors]\nbackground='ffffff'"));
    CHECK(save("two.toml", "[colors]\nbackground='443322'"));
    CHECK(config_read_text("[colors]\nforeground='123456'\n[main]\n"
                           "include=['~/one.toml','~/two.toml']", &cfg));
    CHECK(cfg.foreground == 0x123456 && cfg.background == 0x443322 && !strcmp(cfg.title, "base"));
    CHECK(config_read_text("[main]\ninclude=['~/leaf.toml','~/leaf.toml']", &cfg));
    CHECK(cfg.background == 0x010203 && cfg.locked_title);
    CHECK(!config_read_text("[main]\nlocked-title='true'", &cfg));
    CHECK(!config_read_text("[main]\ninclude='leaf.toml'", &cfg));
    CHECK(!config_read_text("[main]\ninclude=['~/leaf.toml',1]", &cfg));
    CHECK(save("cycle.toml", "[main]\ninclude='~/cycle.toml'"));
    CHECK(!config_read_text("[main]\ninclude='~/cycle.toml'", &cfg));
    CHECK(save("bad.toml", "[main]\ntitle='broken'\nunknown='x'"));
    CHECK(!config_assign(&cfg, "main", "include", "~/bad.toml"));
    CHECK(!strcmp(cfg.title, "base"));
    CHECK(config_assign(&cfg, "main", "include", "~/two.toml"));
    CHECK(cfg.background == 0x443322 && cfg.foreground == 0xabcdef);
    char imports[4096] = "[main]\ninclude=[";
    for (int i = 0; i < 127; ++i) strcat(imports, "'~/leaf.toml',");
    size_t end = strlen(imports);
    strcat(imports, "]");
    CHECK(config_read_text(imports, &cfg));
    strcpy(imports + end, "'~/leaf.toml']");
    CHECK(!config_read_text(imports, &cfg));
    for (int i = 1; i <= 15; ++i) {
        char file[32], text[128];
        snprintf(file, sizeof file, "level%d.toml", i);
        snprintf(text, sizeof text, "[main]\ninclude='~/level%d.toml'", i - 1);
        CHECK(save(file, text));
    }
    CHECK(save("level0.toml", "[main]\ntitle='deep'"));
    CHECK(config_read_text("[main]\ninclude='~/level14.toml'", &cfg));
    CHECK(!config_read_text("[main]\ninclude='~/level15.toml'", &cfg));
    CHECK(!strcmp(cfg.title, "deep"));
    CHECK(save("second.toml","[environment]\nFROM='second'\n[scrollback]\nmultiplier=7"));
    CHECK(save("invalid-layer.toml","[environment]\nFROM='bad'\n[main]\nunknown=true"));
    const char sources[]="SOURCE=base\0SOURCE=second\0SOURCE=base\0SOURCE=second";
    CHECK(save("merge-base.toml","[environment]\nSOURCE='base'\n[colors]\nforeground='abcdef'"));
    CHECK(save("merge-one.toml","[main]\ninclude='~/merge-base.toml'\n[colors]\nbackground='ffffff'"));
    CHECK(save("merge-two.toml","[environment]\nSOURCE='second'\n[colors]\nbackground='aaffee'"));
    CHECK(save("merge-root.toml","[colors]\nforeground='123456'\n[main]\n"
               "include=['~/merge-one.toml','~/merge-two.toml']\ninitial-window-size-pixels='700x500'"));
    CHECK(config_prepare(PATH_ARG("merge-root.toml"),NULL,NULL,&cfg));
    CHECK(cfg.client_width==700 && cfg.client_height==500 && cfg.background==0xaaffee &&
          cfg.foreground==0x123456 && cfg.child_env_count==2 &&
          !memcmp(cfg.child_env,sources,sizeof("SOURCE=base\0SOURCE=second")));
    CHECK(save("merge-bad.toml","[environment]\nSOURCE='leak'\n[colors]\nbackground='invalid'"));
    CHECK(save("merge.js","termen.set('main.include','~/merge-base.toml');"
               "try {termen.set('main.include','~/merge-bad.toml');}"
               "catch {termen.set('colors.background','443322');}"));
    const config_char *size_override[]={PATH_ARG("main.initial-window-size-chars=44x12")};
    CHECK(config_prepare_options((config_source){.path=PATH_ARG("merge-root.toml")},PATH_ARG("merge.js"),NULL,NULL,
                                 &cfg,NULL,NULL,size_override,1));
    CHECK(!cfg.client_width && !cfg.client_height && cfg.columns==44 && cfg.rows==12 &&
          cfg.background==0x443322 && cfg.foreground==0xabcdef && cfg.child_env_count==3 &&
          !memcmp(cfg.child_env,sources,sizeof("SOURCE=base\0SOURCE=second\0SOURCE=base")));
    CHECK(save("merge-one.toml","[main]\ninclude='~/merge-root.toml'"));
    CHECK(!config_assign(&cfg,"main","include","~/merge-root.toml"));
    CHECK(cfg.background==0x443322 && cfg.child_env_count==3 &&
          !memcmp(cfg.child_env,sources,sizeof("SOURCE=base\0SOURCE=second\0SOURCE=base")));
    CHECK(config_assign(&cfg,"main","include","~/merge-two.toml"));
    CHECK(cfg.background==0xaaffee && cfg.child_env_count==4 &&
          !memcmp(cfg.child_env,sources,sizeof sources));
    CHECK(save("blank.toml","[main]"));
    CHECK(save("opacity.js",
        "termen.set('colors.alpha',0.125);termen.set('colors.alpha-mode','all');"
        "termen.set('colors.blur',true);termen.set('colors.flash-alpha',0.75);"
        "for (const bad of [-0.1,1.1,NaN,Infinity,'0.5',true]) {"
        "try {termen.set('colors.alpha',bad);}catch {continue;} throw Error('invalid alpha accepted');}"));
    CHECK(config_prepare(PATH_ARG("blank.toml"),PATH_ARG("opacity.js"),NULL,&cfg));
    CHECK(background_opacity(cfg.effect,NULL)==0.125f && cfg.effect.mode==ALPHA_ALL &&
          cfg.effect.blur && cfg.flash.alpha==0.75f);
    CHECK(save("layers.js",
        "const base='~/基本.toml', second='~/second.toml', bad='~/invalid-layer.toml';"
        "termen.set('main.include',[]);termen.set('main.include',[base,second]);"
        "termen.on('ready',()=>{"
        "for (const paths of [[base,bad],[base,42],[base,'relative.toml'],Array(129).fill(base)]) {"
        "try {termen.set('main.include',paths);}catch {continue;} throw Error('invalid include accepted');}"
        "termen.set('main.title','kept');});"));
    host=NULL;
    CHECK(config_prepare_live(PATH_ARG("blank.toml"),PATH_ARG("layers.js"),NULL,NULL,&cfg,NULL,&host));
    CHECK(cfg.scroll_multiplier==7 && cfg.child_env_count==2 && !strcmp(cfg.child_env+sizeof("FROM=base"),"FROM=second"));
    script_bind(host,&cfg);
    CHECK(script_queue(host,"ready",80,24));
    script_tick(host,&io);
    CHECK(script_take(host,&cfg)==SCRIPT_SETTINGS && !strcmp(cfg.title,"kept"));
    CHECK(cfg.scroll_multiplier==7 && cfg.child_env_count==2 && !strcmp(cfg.child_env+sizeof("FROM=base"),"FROM=second"));
    script_close(host);
    const config_char *layers[]={PATH_ARG("main.include=['~/second.toml','~/基本.toml']")};
    CHECK(config_prepare_options((config_source){.path=PATH_ARG("blank.toml")},NULL,NULL,NULL,&cfg,NULL,NULL,layers,1));
    CHECK(cfg.scroll_multiplier==3 && cfg.child_env_count==2 && !strcmp(cfg.child_env+sizeof("FROM=second"),"FROM=base"));
    CHECK(save("override.toml","[main]\ntitle='file'\nlocked-title=false"));
    CHECK(save("override.js","termen.set('main.title','script');"));
    const config_char *items[]={
        PATH_ARG("include=['~/leaf.toml']"), PATH_ARG("title=12345"), PATH_ARG("locked-title=YeS"),
        PATH_ARG("scrollback.lines=42"), PATH_ARG("colors.foreground=123456"),
        PATH_ARG("colors-light.background=abc123"), PATH_ARG("environment.VALUE=one=two"),
        PATH_ARG("main.title=中文 = final")
    };
    CHECK(config_prepare_options((config_source){.path=PATH_ARG("override.toml")},PATH_ARG("override.js"),NULL,NULL,
                                 &cfg,NULL,NULL,items,sizeof items/sizeof items[0]));
    CHECK(!strcmp(cfg.title,"中文 = final") && cfg.locked_title && cfg.scrollback_lines==42);
    CHECK(cfg.foreground==0x123456 && cfg.inactive.background==0xabc123);
    CHECK(!strcmp(cfg.child_env,"VALUE=one=two"));
    CHECK(save("override.toml","[main]\ntitle='changed'\nlocked-title=false"));
    CHECK(config_prepare(PATH_ARG("override.toml"),PATH_ARG("override.js"),&cfg,&cfg));
    CHECK(!strcmp(cfg.title,"中文 = final") && cfg.locked_title && cfg.override_count==8);
    const config_char *bad[]={PATH_ARG("title=changed"),PATH_ARG("scrollback.lines=-1")};
    CHECK(!config_prepare_options((config_source){.path=PATH_ARG("override.toml")},NULL,NULL,NULL,&cfg,NULL,NULL,bad,2));
    CHECK(!strcmp(cfg.title,"中文 = final"));
    CHECK(save("groups.toml","[key-bindings]\npipe-selected=['[file] F1','[file2] F2']"));
    CHECK(save("groups.js","termen.set('key-bindings.pipe-selected',['[script] F3','[script2] F4']);"
          "try { termen.set('key-bindings.pipe-selected',['[bad] F1','[bad2] F1']); } catch {}"));
    CHECK(config_prepare(PATH_ARG("groups.toml"),PATH_ARG("groups.js"),NULL,&cfg));
    CHECK(!termole_shortcut(&cfg.shortcuts,112,0));
    unsigned action=termole_shortcut(&cfg.shortcuts,115,0);
    CHECK(termole_pipe_action(action) && !strcmp(config_pipe_command(&cfg,action),"script2"));
    const config_char *groups[]={PATH_ARG("key-bindings.pipe-selected=['[one] F5','[two] F6']")};
    CHECK(config_prepare_options((config_source){.path=PATH_ARG("groups.toml")},PATH_ARG("groups.js"),NULL,NULL,
                                 &cfg,NULL,NULL,groups,1));
    CHECK(config_prepare(PATH_ARG("groups.toml"),PATH_ARG("groups.js"),&cfg,&cfg));
    CHECK(!termole_shortcut(&cfg.shortcuts,115,0));
    action=termole_shortcut(&cfg.shortcuts,117,0);
    CHECK(termole_pipe_action(action) && !strcmp(config_pipe_command(&cfg,action),"two"));
    const config_char *injected[]={PATH_ARG("key-bindings.pipe-selected=['[one] F5']\nother=['[two] F6']")};
    CHECK(!config_prepare_options((config_source){.path=PATH_ARG("groups.toml")},NULL,NULL,NULL,&cfg,NULL,NULL,injected,1));
    CHECK(save("mouse.js","termen.set('mouse-bindings.pipe-selected',['[left] BTN_SIDE','[right] BTN_EXTRA']);"
          "try { termen.set('mouse-bindings.pipe-selected',['[bad] BTN_SIDE','[bad2] BTN_SIDE']); } catch {}"));
    CHECK(config_prepare(PATH_ARG("groups.toml"),PATH_ARG("mouse.js"),NULL,&cfg));
    action=mouse_lookup(&cfg.mouse,129,0,1);
    CHECK(termole_pipe_action(action) && !strcmp(config_pipe_command(&cfg,action),"right"));
    const config_char *mouse[]={PATH_ARG("mouse-bindings.pipe-selected=['[new] Alt+BTN_SIDE']")};
    CHECK(config_prepare_options((config_source){.path=PATH_ARG("groups.toml")},PATH_ARG("mouse.js"),NULL,NULL,&cfg,NULL,NULL,mouse,1));
    CHECK(!mouse_lookup(&cfg.mouse,129,0,1));
    action=mouse_lookup(&cfg.mouse,128,2,1);
    CHECK(termole_pipe_action(action) && !strcmp(config_pipe_command(&cfg,action),"new"));
    action=termole_shortcut(&cfg.shortcuts,112,0);
    CHECK(termole_pipe_action(action) && !strcmp(config_pipe_command(&cfg,action),"file"));
    return 0;
}
