#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "host.h"
#include "gui/bitmap.h"
#include "common/render_batch.h"
#include "standalone_palette.h"
#include "terminal_spawn.h"
#include "launch.h"
#ifdef _WIN32
#include <shellapi.h>
#else
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#endif
#include <string.h>
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "failed at line %d: %s\n", __LINE__, #expr); return 1; } } while (0)

int main(int count,char **args)
{
#ifndef _WIN32
    if (count>1 && !strcmp(args[1],"--literal-probe")) {
        if (count!=4 || strcmp(args[3],"中文 \" --extra \\")) return 1;
        FILE *out=fopen(args[2],"wx");
        return !out || fclose(out);
    }
    if (args[0][0]=='/') {
        char folder[]="/tmp/termen-url-XXXXXX",path[128],pattern[4096];
        CHECK(mkdtemp(folder));
        snprintf(path,sizeof path,"%s/result",folder);
        CHECK(snprintf(pattern,sizeof pattern,"\"%s\" --literal-probe %s ${url}",args[0],path)<(int)sizeof pattern);
        bell_state state={0};
        CHECK(launch_url(&state,pattern,"中文 \" --extra \\"));
        for (int i=0;i<200 && state.children;++i) {
            nanosleep(&(struct timespec){0,10000000},NULL);
            bell_reap(&state);
        }
        CHECK(!state.children && !unlink(path) && !rmdir(folder));
    }
#else
    (void)count;
    (void)args;
#endif
    CHECK(!config_path_absolute(NULL));
#ifdef _WIN32
    const wchar_t *relative[]={L"",L"relative",L"D:relative",L"\\rooted",L"/rooted",L"~/cfg",L"\\\\",L"///server"};
    const wchar_t *rooted[]={L"D:\\用户 配置",L"C:/data",L"\\\\server\\share",L"//server/share",L"\\/server/share"};
#else
    const char *relative[]={"","relative","D:relative","\\rooted","~/cfg","C:/data"};
    const char *rooted[]={"/rooted","/用户 配置","//server/share"};
#endif
    for (size_t i=0;i<sizeof relative/sizeof *relative;i++) CHECK(!config_path_absolute(relative[i]));
    for (size_t i=0;i<sizeof rooted/sizeof *rooted;i++) CHECK(config_path_absolute(rooted[i]));
    startup_config cfg = {0};
    char input[]="\xef\xbb\xbf[main]\nshell='pwsh.exe'\nfont='Consolas:size=15'\n"
                 "[colors]\nbackground='1234ff'\n[scrollback]\nmultiplier=1.5";
    CHECK(config_read_text("[touch]\nlong-press-delay=0",&cfg) && !cfg.long_press_delay);
    CHECK(config_read_text("[touch]\nlong-press-delay=4294967295.0",&cfg) && cfg.long_press_delay==UINT32_MAX);
    CHECK(!config_read_text("[touch]\nlong-press-delay=-1",&cfg));
    CHECK(!config_read_text("[touch]\nlong-press-delay=1.5",&cfg));
    CHECK(!config_read_text("[touch]\nlong-press-delay=4294967296",&cfg));
    CHECK(config_read_text(input,&cfg));
    CHECK(cfg.long_press_delay==400);
    memset(input,0,sizeof input);
    const char *invalid_toml[]={"[main","[colors]\nforeground='ff00g0'","[main]\nfont='a:size=nan'",
        "[main]\nfont='Consolas, ,Arial'","[main]\nfont='a,b,c,d,e,f,g,h,i'",
        "[scrollback]\nmultiplier=inf","[main]\nunknown=1"};
    for (unsigned i=0;i<sizeof invalid_toml/sizeof *invalid_toml;++i) {
        CHECK(!config_read_text(invalid_toml[i],&cfg));
        CHECK(!strcmp(cfg.shell,"pwsh.exe") && !strcmp(cfg.family,"Consolas") &&
              cfg.pixels==20 && cfg.background==0x1234ff && cfg.scroll_multiplier==1.5f);
    }
    CHECK(config_assign(&cfg,"main","font","a,b,c,d,e,f,g,h"));
    CHECK(config_read_text("[url]\nlaunch='browser.exe --open ${url}'",&cfg));
    const char *bad_url[]={"browser.exe","${url} arg","browser.exe --url=${url}",
        "browser.exe\n${url}","browser.exe ${match}","browser.exe \"${url}"};
    for (unsigned i=0;i<sizeof bad_url/sizeof *bad_url;++i) {
        CHECK(!config_assign(&cfg,"url","launch",bad_url[i]));
        CHECK(!strcmp(cfg.url_launch,"browser.exe --open ${url}"));
    }
    static char long_url[32768];
    memset(long_url,'x',sizeof long_url-1);
    launch_command cmd;
    CHECK(!launch_expand(&cmd,cfg.url_launch,"${url}",long_url));
    const char *sample="中文 \" --extra \\";
    CHECK(!launch_expand(&cmd,"${match} arg","${match}",sample));
    CHECK(launch_expand(&cmd,"\"test app.exe\" --value ${match}","${match}",sample));
    CHECK(!strcmp(cmd.argv[0],"test app.exe") && !strcmp(cmd.argv[1],"--value") &&
          !strcmp(cmd.argv[2],sample) && !cmd.argv[3]);
#ifdef _WIN32
    wchar_t line[256];
    CHECK(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,cmd.line,-1,line,256));
    int argc=0;
    wchar_t **argv=CommandLineToArgvW(line,&argc);
    CHECK(argv && argc==3 && !wcscmp(argv[0],L"test app.exe") && !wcscmp(argv[1],L"--value") &&
          !wcscmp(argv[2],L"中文 \" --extra \\"));
    LocalFree(argv);
#endif
    launch_free(&cmd);
    const char *spec="[main]\nfont='Consolas:fontfeatures=ss01:fontfeatures=cv01=1:fontfeatures=cv06=2:fontfeatures=ss01=0,Calibri:fontfeatures=onum'";
    CHECK(config_read_text(spec,&cfg));
    termole_face_list saved=cfg.face_sizes.lists[0];
    CHECK(saved.faces[0].feature_count==3 && !saved.faces[0].features[0].value &&
          saved.faces[0].features[2].value==2 && saved.faces[1].feature_count==1);
    CHECK(config_read_text(spec,&cfg) && !memcmp(&saved,&cfg.face_sizes.lists[0],sizeof saved));
    char feature_spec[512];
    const char *bad_tags[]={"abc","abcd=","abcd=-1","abcde","abcd=4294967296","ab?d","abcd=1_2"};
    for (unsigned i=0;i<sizeof bad_tags/sizeof *bad_tags;++i) {
        snprintf(feature_spec,sizeof feature_spec,"[main]\nfont='Consolas:fontfeatures=%s'",bad_tags[i]);
        CHECK(!config_read_text(feature_spec,&cfg));
        CHECK(!memcmp(&saved,&cfg.face_sizes.lists[0],sizeof saved));
    }
    snprintf(feature_spec,sizeof feature_spec,"%.*s:fontfeatures=onum=0'",(int)strlen(spec)-1,spec);
    CHECK(config_read_text(feature_spec,&cfg) && memcmp(&saved,&cfg.face_sizes.lists[0],sizeof saved));
    strcpy(feature_spec,"[main]\nfont='Consolas");
    for (int i=0;i<16;++i) sprintf(feature_spec+strlen(feature_spec),":fontfeatures=ss%02d",i);
    strcat(feature_spec,":fontfeatures=ss01=0'");
    CHECK(config_read_text(feature_spec,&cfg) && cfg.face_sizes.lists[0].faces[0].feature_count==16);
    strcpy(feature_spec+strlen(feature_spec)-1,":fontfeatures=cv01'");
    CHECK(!config_read_text(feature_spec,&cfg));
    CHECK(config_read_text("",&cfg) && cfg.render_lower_ns==500000 && cfg.render_upper_ns==8333333);
    CHECK(!cfg.face_sizes.workers_set && cfg.face_sizes.scaling_filter==FILTER_LANCZOS3);
    CHECK(config_read_text("[main]\nworkers=0",&cfg) && cfg.face_sizes.workers_set && cfg.face_sizes.workers==0);
    CHECK(config_read_text("[main]\nworkers=4",&cfg) && cfg.face_sizes.workers==4);
    CHECK(config_read_text("[main]\nworkers=4294967295",&cfg) && cfg.face_sizes.workers==UINT32_MAX);
    CHECK(!config_read_text("[main]\nworkers=-1",&cfg));
    CHECK(!config_read_text("[main]\nworkers=2.5",&cfg));
    CHECK(!config_read_text("[main]\nworkers=4294967296",&cfg));
    CHECK(!config_read_text("[main]\nworkers=true",&cfg));
    const char *filters[]={"lanczos3","none","nearest","bilinear","impulse","box","linear",
                           "cubic","gaussian","lanczos2","lanczos3-stretched"};
    for (unsigned i=0;i<FILTER_COUNT;++i) {
        char option[128];
        snprintf(option,sizeof option,"[tweak]\nscaling-filter='%s'",filters[i]);
        CHECK(config_read_text(option,&cfg) && cfg.face_sizes.scaling_filter==i);
    }
    CHECK(!config_read_text("[tweak]\nscaling-filter='unknown'",&cfg));
    CHECK(!config_read_text("[tweak]\nscaling-filter=1",&cfg));
    CHECK(config_read_text("[tweak]\nsurface-bit-depth='auto'",&cfg) && !cfg.face_sizes.surface_depth);
    CHECK(config_read_text("[tweak]\nsurface-bit-depth='8-bit'",&cfg) && cfg.face_sizes.surface_depth==8);
    CHECK(config_read_text("[tweak]\nsurface-bit-depth='10-bit'",&cfg) && cfg.face_sizes.surface_depth==10);
    CHECK(config_read_text("[tweak]\nsurface-bit-depth='16-bit'",&cfg) && cfg.face_sizes.surface_depth==16);
    CHECK(!config_read_text("[tweak]\nsurface-bit-depth='12-bit'",&cfg));
    CHECK(!config_read_text("[tweak]\nsurface-bit-depth=8",&cfg));
    CHECK(!config_read_text("[tweak]\ndelayed-render-lower=-1",&cfg));
    CHECK(!config_read_text("[tweak]\ndelayed-render-lower=0.5",&cfg));
    CHECK(!config_read_text("[tweak]\ndelayed-render-lower=16666667",&cfg));
    CHECK(!config_read_text("[tweak]\ndelayed-render-upper=500000",&cfg));
    CHECK(config_read_text("[tweak]\ndelayed-render-upper=16666666\ndelayed-render-lower=0",&cfg));
    render_batch timing;
    render_configure(&timing,250,701);
    render_extend(&timing,10);
    CHECK(timing.due==13);
    render_extend(&timing,12);
    CHECK(timing.due==15);
    render_extend(&timing,14);
    render_extend(&timing,16);
    CHECK(timing.due==18);
    render_extend(&timing,20);
    CHECK(timing.due==18 && !render_remaining(&timing,20));
    render_extend(&timing,22);
    CHECK(timing.due==25);
#ifdef _WIN32
    HANDLE timer=CreateWaitableTimerW(NULL,FALSE,NULL);
    CHECK(timer && render_arm(timer,5000));
    CHECK(WaitForSingleObject(timer,1000)==WAIT_OBJECT_0);
    CHECK(WaitForSingleObject(timer,2)==WAIT_TIMEOUT);
    CHECK(render_arm(timer,1000000) && CancelWaitableTimer(timer));
    CloseHandle(timer);
#endif
    render_configure(&timing,0,701);
    render_extend(&timing,22);
    CHECK(!timing.due);
    render_configure(&timing,250,0);
    render_extend(&timing,22);
    CHECK(!timing.due);
    CHECK(config_read_text("[main]",&cfg) && !cfg.login_shell);
    CHECK(config_read_text("[main]\nlogin-shell=true",&cfg) && cfg.login_shell);
    CHECK(!config_read_text("[main]\nlogin-shell='yes'",&cfg));
    CHECK(!config_read_text("[main]\nlogin-shell='true'",&cfg));
    CHECK(!config_read_text("[main]\nlogin-shell=1",&cfg));
    CHECK(config_read_text("",&cfg));
    CHECK(mouse_bypass(&cfg.mouse,5) && !mouse_bypass(&cfg.mouse,4));
    CHECK(mouse_lookup(&cfg.mouse,0,5,2)==MOUSE_TOKEN && mouse_lookup(&cfg.mouse,0,0,5)==MOUSE_ROW);
    CHECK(config_assign(&cfg,"mouse-bindings","select-quote","none"));
    CHECK(mouse_lookup(&cfg.mouse,0,0,3)==MOUSE_WORD);
    CHECK(config_assign(&cfg,"mouse-bindings","fullscreen","BTN_MIDDLE Alt+BTN_RIGHT-2"));
    CHECK(!config_valid_shortcuts(&cfg));
    CHECK(config_assign(&cfg,"mouse-bindings","primary-paste","none") && config_valid_shortcuts(&cfg));
    CHECK(mouse_lookup(&cfg.mouse,2,2,2)==ACTION_FULLSCREEN);
    CHECK(config_assign(&cfg,"mouse-bindings","maximize","Shift+BTN_WHEEL_LEFT"));
    CHECK(!config_valid_shortcuts(&cfg));
    CHECK(config_assign(&cfg,"mouse-bindings","selection-override-modifiers","none"));
    CHECK(config_valid_shortcuts(&cfg) && !mouse_bypass(&cfg.mouse,1));
    CHECK(mouse_lookup(&cfg.mouse,66,1,1)==MOUSE_MAXIMIZE);
    CHECK(config_assign(&cfg,"mouse-bindings","minimize","Mod4+Mod1+BTN_EXTRA-2"));
    CHECK(mouse_lookup(&cfg.mouse,129,10,2)==MOUSE_MINIMIZE && !mouse_lookup(&cfg.mouse,129,2,2));
    const char *bad_mouse[]={"Control+Control+BTN_LEFT","Super+Mod4+BTN_SIDE","BTN_UNKNOWN",
        "BTN_LEFT-0","BTN_LEFT-256","BTN_LEFT--","BTN_WHEEL_BACK-2"};
    for (unsigned i=0;i<sizeof bad_mouse/sizeof *bad_mouse;++i)
        CHECK(!config_assign(&cfg,"mouse-bindings","minimize",bad_mouse[i]));
    CHECK(config_assign(&cfg,"mouse-bindings","selection-override-modifiers","Super"));
    CHECK(!config_valid_shortcuts(&cfg));
    CHECK(config_read_text("[key-bindings]\npipe-selected='[keyboard.exe] F9'\n"
        "[mouse-bindings]\npipe-selected=['[other] BTN_SIDE','[mouse.exe] Alt+BTN_LEFT']\nscrollback-home='BTN_WHEEL_LEFT'",&cfg));
    CHECK(mouse_lookup(&cfg.mouse,66,0,1)==ACTION_SCROLL_HOME);
    unsigned ma=mouse_lookup(&cfg.mouse,0,2,1);
    CHECK(termole_pipe_action(ma) && !strcmp(config_pipe_command(&cfg,ma),"mouse.exe"));
    CHECK(!config_read_text("[key-bindings]\nselect-row='F8'",&cfg));
    CHECK(!strcmp(config_pipe_command(&cfg,termole_shortcut(&cfg.shortcuts,120,0)),"keyboard.exe"));
    CHECK(config_read_text("[key-bindings]\npipe-visible='[tool.exe \"[example]\"] Control+F7'\n"
        "pipe-selected='[save] F8'\npipe-scrollback='[history] F9'\npipe-command-output='[output] F10'",&cfg));
    CHECK(!strcmp(cfg.pipe_command[0],"tool.exe \"[example]\""));
    CHECK(termole_shortcut(&cfg.shortcuts,118,4)==ACTION_PIPE_VISIBLE);
    CHECK(termole_shortcut(&cfg.shortcuts,119,0)==ACTION_PIPE_SELECTED);
    CHECK(termole_shortcut(&cfg.shortcuts,120,0)==ACTION_PIPE_SCROLLBACK);
    CHECK(termole_shortcut(&cfg.shortcuts,121,0)==ACTION_PIPE_OUTPUT);
    const char *bad_pipe[]={"F2","[] F2","[ ] F2","[tool]","[tool] F8"};
    for (size_t i=0;i<sizeof bad_pipe/sizeof *bad_pipe;i++)
        CHECK(!config_assign(&cfg,"key-bindings","pipe-visible",bad_pipe[i]));
    CHECK(config_assign(&cfg,"key-bindings","pipe-visible","none"));
    CHECK(!cfg.pipe_command[0][0] && !termole_shortcut(&cfg.shortcuts,118,4));
    CHECK(termole_shortcut(&cfg.shortcuts,119,0)==ACTION_PIPE_SELECTED);
    CHECK(!config_read_text("[key-bindings]\npipe-visible='[tool] Control+Shift+r'",&cfg));
    CHECK(config_read_text("[key-bindings]\npipe-visible=['[first] F1 F3','[second] F2']\n"
        "pipe-scrollback=['[history] F4','[more] F5']",&cfg));
    unsigned second=termole_shortcut(&cfg.shortcuts,113,0);
    CHECK(termole_shortcut(&cfg.shortcuts,112,0)==ACTION_PIPE_VISIBLE);
    CHECK(termole_shortcut(&cfg.shortcuts,114,0)==ACTION_PIPE_VISIBLE);
    CHECK(termole_pipe_action(second) && termole_pipe_source(second)==0);
    CHECK(!strcmp(config_pipe_command(&cfg,second),"second"));
    CHECK(termole_history_action(termole_shortcut(&cfg.shortcuts,116,0)));
    const char *duplicate[]={"[new] F1","[other] F1"};
    CHECK(!config_pipe_targets(&cfg,"pipe-visible",duplicate,2));
    CHECK(!strcmp(config_pipe_command(&cfg,second),"second"));
    CHECK(config_assign(&cfg,"key-bindings","pipe-visible","[replacement] F6"));
    CHECK(!termole_shortcut(&cfg.shortcuts,112,0) && !termole_shortcut(&cfg.shortcuts,113,0));
    CHECK(config_assign(&cfg,"key-bindings","pipe-scrollback","none"));
    CHECK(!termole_shortcut(&cfg.shortcuts,115,0) && !termole_shortcut(&cfg.shortcuts,116,0));
    CHECK(!config_read_text("[key-bindings]\npipe-visible=[]",&cfg));
    CHECK(!config_read_text("[key-bindings]\npipe-visible=['[tool] F2',42]",&cfg));
    CHECK(!config_read_text("[key-bindings]\npipe-visible=['[tool] F2','none']",&cfg));
    CHECK(!config_read_text("[key-bindings]\npipe-visible=['[tool] F2','[x] Control+Shift+r']",&cfg));
    CHECK(!config_read_text("[key-bindings]\nquit=['[tool] F2']",&cfg));
    memset(&cfg,0,sizeof cfg);
    CHECK(config_read_text("[main]\ndpi-aware=true\nfont='Consolas:pixelsize=16'\n"
        "font-bold='Consolas:pixelsize=18.5:weight=bold'\nfont-italic='Courier New:size=12:slant=italic'",&cfg));
    CHECK(cfg.face_sizes.lists[1].faces[0].pixels==18.5 && cfg.face_sizes.lists[1].faces[0].weight==700);
    termole_face_sizes saved_faces=cfg.face_sizes;
    const char *invalid_faces[]={"A:weight=regular:weight=bold","A:slant=roman:slant=italic","A:weight=other",
        "A:antialias=yes","A:antialias=true:antialias=false","A:slant=","A:pixelsize=0","A:pixelsize=nan","A:pixelsize=129","A:size=12:size=9",
        "A:pixelsize=12:pixelsize=9","A:size=12,Courier New:size=nan","A:weight=medium:"};
    for (size_t i=0;i<sizeof invalid_faces/sizeof *invalid_faces;++i) {
        CHECK(!config_assign(&cfg,"main","font-italic",invalid_faces[i]));
        CHECK(!memcmp(&cfg.face_sizes,&saved_faces,sizeof saved_faces));
    }
    CHECK(config_assign(&cfg,"main","font","Courier New"));
    CHECK(cfg.face_sizes.lists[0].faces[0].pixels==16 && cfg.face_sizes.lists[1].faces[0].pixels==18.5);
    CHECK(config_assign(&cfg,"main","font","Courier New:size=12"));
    CHECK(cfg.face_sizes.lists[0].faces[0].points==12 && !cfg.face_sizes.lists[0].faces[0].pixels);
    CHECK(config_read_text("[main]",&cfg) && !cfg.app_id[0]);
    char id[258]={0};
    for (int i=0;i<64;++i) memcpy(id+i*4,"\xf0\x9f\xa6\x80",4);
    CHECK(config_assign(&cfg,"main","app-id",id) && !strcmp(cfg.app_id,id));
    id[256]='x';
    CHECK(!config_assign(&cfg,"main","app-id",id) && strlen(cfg.app_id)==256);
    CHECK(!config_read_text("[main]\napp-id='two words'",&cfg));
    CHECK(!config_read_text("[main]\napp-id=42",&cfg));
    CHECK(!config_assign(&cfg,"main","app-id",""));
    CHECK(!config_assign(&cfg,"main","app-id","a\xc2\x9f"));
    CHECK(!config_assign(&cfg,"main","app-id","a\xf0\x9f"));
    CHECK(config_read_text("", &cfg));
    CHECK(cfg.layout.left==8 && cfg.layout.right==8 && cfg.layout.top==6 && cfg.layout.bottom==6);
    CHECK(config_read_text("[main]\npad='8x6'", &cfg));
    CHECK(cfg.layout.snap && grid_horizontal(cfg.layout) == 16 && grid_vertical(cfg.layout) == 12);
    const char *bad_pad[] = {"", "-1x2", "1x", "1x2x3", "1x2x3x4x5", "65536x0", "0x0 none", "1x2 center extra"};
    for (size_t i = 0; i < sizeof bad_pad / sizeof *bad_pad; ++i) {
        CHECK(!config_assign(&cfg, "main", "pad", bad_pad[i]));
        CHECK(cfg.style.pad_x == 8 && cfg.style.pad_y == 6);
    }
    CHECK(config_read_text("[main]\npad='1x3x6x8 center-when-fullscreen'", &cfg));
    grid_layout pad;
    CHECK(grid_scale(cfg.layout,144,&pad));
    CHECK(80*10+grid_horizontal(pad)==811 && 24*20+grid_vertical(pad)==497);
    for (int i=0; i<2; ++i) {
        grid_align(pad,&cfg.style,820,512,10,20,true,false);
        CHECK(cfg.style.pad_x==6 && cfg.style.pad_y==12);
        CHECK(grid_cells(820-grid_horizontal(pad),10)==80 && grid_cells(512-grid_vertical(pad),20)==24);
    }
    grid_align(pad,&cfg.style,820,512,10,20,false,true);
    CHECK(cfg.style.pad_x==2 && cfg.style.pad_y==5);
    CHECK(config_assign(&cfg,"main","pad","1x3x6x8 CENTER-when-maximized-and-fullscreen"));
    CHECK(grid_scale(cfg.layout,144,&pad));
    grid_align(pad,&cfg.style,820,512,10,20,false,true);
    CHECK(cfg.style.pad_x==6 && cfg.style.pad_y==12);
    grid_align(pad,&cfg.style,1,1,10,20,true,false);
    CHECK(cfg.style.pad_x==2 && cfg.style.pad_y==5 && grid_cells(1-grid_horizontal(pad),10)==1);
    CHECK(!grid_scale((grid_layout){.left=65535},144,&pad));
    CHECK(config_read_text("[main]\npad='1x2x4x5 center'\nresize-by-cells=false",&cfg));
    CHECK(!cfg.layout.snap && grid_scale(cfg.layout,144,&pad));
    CHECK(grid_snap_extent(880+grid_horizontal(pad)+4,grid_horizontal(pad),11)==880+grid_horizontal(pad));
    CHECK(grid_snap_extent(880+grid_horizontal(pad)+6,grid_horizontal(pad),11)==891+grid_horizontal(pad));
    CHECK(grid_snap_extent(480+grid_vertical(pad)-9,grid_vertical(pad),20)==480+grid_vertical(pad));
    CHECK(grid_snap_extent(480+grid_vertical(pad)+12,grid_vertical(pad),20)==500+grid_vertical(pad));
    CHECK(!config_read_text("[main]\nresize-by-cells=1",&cfg));
    CHECK(!config_read_text("[main]\nresize-keep-grid=1",&cfg));
    CHECK(config_read_text("", &cfg) && cfg.layout.delay_ms == 100 && cfg.layout.snap && cfg.resize_keep_grid);
    CHECK(config_read_text("[main]\nresize-delay-ms=0\nresize-keep-grid=false\nresize-by-cells=false\npad='2x3'",&cfg));
    CHECK(!cfg.layout.delay_ms && !cfg.layout.snap && !cfg.resize_keep_grid);
    CHECK(config_read_text("[main]\nresize-keep-grid=true",&cfg) && cfg.resize_keep_grid);
    CHECK(!config_read_text("[main]\nresize-delay-ms=-1",&cfg));
    CHECK(!config_read_text("[main]\nresize-delay-ms=2.5",&cfg));
    CHECK(!config_read_text("[main]\nresize-delay-ms=2147483648",&cfg));
    CHECK(config_read_text("[main]\nterm='xterm-256color'\n[environment]\nVAR='中文=1'\nEMPTY=''", &cfg));
    CHECK(cfg.child_env_count == 3 && !strcmp(cfg.child_env, "TERM=xterm-256color"));
    const char *entry = cfg.child_env + strlen(cfg.child_env) + 1;
    CHECK(!strcmp(entry, "VAR=中文=1") && !strcmp(entry + strlen(entry) + 1, "EMPTY="));
    const char *bad_env[] = {"''='bad'", "tErM='bad'", "'a=b'='bad'", "'=C:'='bad'",
                             "\"a\\u0000b\"='bad'", "bad=\"x\\u0000y\"", "bad=42"};
    for (size_t i = 0; i < sizeof bad_env / sizeof *bad_env; ++i) {
        char text[128];
        snprintf(text, sizeof text, "[environment]\n%s", bad_env[i]);
        CHECK(!config_read_text(text, &cfg));
    }
    CHECK(!config_read_text("[main]\nterm=''", &cfg));
    CHECK(config_read_text("", &cfg) && !cfg.child_env_count);
    CHECK(termole_shortcut(&cfg.shortcuts,'R',5)==ACTION_SEARCH_START);
    CHECK(!termole_shortcut(&cfg.shortcuts,'R',4));
    CHECK(termole_mode_lookup(&cfg.shortcuts,0,'R',4)==MODE_FIND_PREV);
    CHECK(!config_read_text("[url-bindings]\ncancel='F9'\ntoggle-url-visible='F9'",&cfg));
    CHECK(!config_read_text("[search-bindings]\ncursor-left='F9'\ncommit='F9'",&cfg));
    CHECK(!config_read_text("[search-bindings]\nfind-prev='Control+ISO_Left_Tab'\nfind-next='Shift+Control+Tab'",&cfg));
    CHECK(!config_read_text("[search-bindings]\ncommit='Control+r'",&cfg));
    CHECK(config_read_text("[key-bindings]\nsearch-start='F9'\n[url-bindings]\ncancel='Escape'\n"
        "toggle-url-visible='F9'\n[search-bindings]\nprimary-paste='none'\n"
        "scrollback-up-half-page='F9'\nfind-prev='Control+ISO_Left_Tab'",&cfg));
    CHECK(termole_shortcut(&cfg.shortcuts,120,0)==ACTION_SEARCH_START);
    CHECK(!termole_shortcut(&cfg.shortcuts,'R',5));
    CHECK(termole_mode_lookup(&cfg.shortcuts,1,120,0)==MODE_URL_TOGGLE_URL_VISIBLE);
    CHECK(termole_mode_lookup(&cfg.shortcuts,0,120,0)==MODE_SCROLLBACK_UP_HALF_PAGE);
    CHECK(termole_mode_lookup(&cfg.shortcuts,0,'Y',4)==MODE_CLIPBOARD_PASTE);
    CHECK(termole_mode_lookup(&cfg.shortcuts,0,9,5)==MODE_FIND_PREV);
    CHECK(!termole_mode_lookup(&cfg.shortcuts,0,45,1));
    CHECK(cfg.shortcuts.modes.replaced & (UINT64_C(1)<<MODE_PRIMARY_PASTE));
    CHECK(!(cfg.shortcuts.modes.replaced & (UINT64_C(1)<<MODE_UNICODE_INPUT)));
    CHECK(config_read_text("[key-bindings]\nsearch-start='none'\n[search-bindings]\n"
          "cursor-left='F9'\ncommit='none'",&cfg));
    CHECK(!termole_shortcut(&cfg.shortcuts,'R',5));
    CHECK(!termole_mode_lookup(&cfg.shortcuts,0,13,0));
    CHECK(termole_mode_lookup(&cfg.shortcuts,0,120,0)==MODE_CURSOR_LEFT);
    CHECK(config_read_text("",&cfg));
    CHECK(!termole_shortcut(&cfg.shortcuts,120,0) && !termole_shortcut(&cfg.shortcuts,121,0));
    CHECK(!config_read_text("[key-bindings]\nmaximize='Shift+Shift+m'",&cfg));
    CHECK(!config_read_text("[key-bindings]\nmaximize='Super+Mod4+m'",&cfg));
    CHECK(!config_read_text("[key-bindings]\nmaximize='Alt+F25'",&cfg));
    CHECK(!config_read_text("[key-bindings]\nmissing='Alt+m'",&cfg));
    CHECK(config_read_text("[key-bindings]\nmaximize='Mod4+Mod1+m'\nminimize='Alt+m'",&cfg));
    CHECK(termole_shortcut(&cfg.shortcuts,'M',10)==ACTION_MAXIMIZE);
    CHECK(termole_shortcut(&cfg.shortcuts,'M',2)==ACTION_MINIMIZE);
    CHECK(!config_read_text("[key-bindings]\nmaximize='Mod4+Mod1+m'\n[text-bindings]\nx='Super+Alt+m'",&cfg));
    CHECK(!config_read_text("[key-bindings]\nmaximize='F9'\nminimize='F9'",&cfg));
    CHECK(!config_read_text("[key-bindings]\nmaximize='Control+Shift+R'",&cfg));
    CHECK(!config_read_text("[key-bindings]\nmaximize='F9'\n[search-bindings]\ncursor-left='F9'\ncommit='F9'",&cfg));
    CHECK(config_read_text("[key-bindings]\nmaximize='F9'\nminimize='F10'\nfullscreen='F8'\n"
                           "[search-bindings]\ncursor-left='F9'\ncommit='none'",&cfg));
    CHECK(termole_mode_lookup(&cfg.shortcuts,0,120,0)==MODE_CURSOR_LEFT);
    CHECK(!termole_mode_lookup(&cfg.shortcuts,0,13,0));
    CHECK(termole_shortcut(&cfg.shortcuts,120,0)==ACTION_MAXIMIZE);
    CHECK(termole_shortcut(&cfg.shortcuts,121,0)==ACTION_MINIMIZE);
    CHECK(config_assign(&cfg,"key-bindings","maximize","none"));
    CHECK(!termole_shortcut(&cfg.shortcuts,120,0));
    CHECK(termole_shortcut(&cfg.shortcuts,121,0)==ACTION_MINIMIZE);
    CHECK(!config_read_text("[search-bindings]\nunknown='F8'",&cfg));
    CHECK(!config_read_text("[url-bindings]\nfind-prev='F8'",&cfg));
    CHECK(termole_shortcut(&cfg.shortcuts,'U',5)==ACTION_UNICODE_INPUT);
    CHECK(config_read_text("",&cfg) && cfg.style.url_style==4 && !cfg.style.osc8_always &&
          cfg.style.url_letters.count==14 && cfg.style.url_letters.letters[0]=='S');
    CHECK(config_read_text("[url]\nlabel-letters='zX'\nstyle='single'\nosc8-underline='always'\n"
          "[colors]\nurls='ff0088'\njump-labels='282c34 f6c982'\n"
          "[colors-light]\njump-labels='f7f4ed 9e5c10'",&cfg));
    CHECK(cfg.style.url_letters.count==2 && cfg.style.url_letters.letters[0]=='Z' &&
          cfg.style.url_style==1 && cfg.style.osc8_always && cfg.style.has_url_color &&
          cfg.style.url_color==0xff0088 && cfg.style.jump_bg==0xf6c982);
    config_set_theme(&cfg,true);
    CHECK(cfg.style.jump_fg==0xf7f4ed && cfg.style.jump_bg==0x9e5c10 && !cfg.style.has_url_color &&
          cfg.style.url_letters.letters[0]=='Z' && cfg.style.osc8_always && cfg.style.url_style==1);
    CHECK(!config_assign(&cfg,"url","label-letters","aA") && cfg.style.url_letters.letters[0]=='Z');
    CHECK(!config_read_text("[url]\nstyle='bold'",&cfg));
    CHECK(!config_read_text("[url]\nosc8-underline='never'",&cfg));
    CHECK(!config_read_text("[url]\nregex='https?://test'",&cfg));
    CHECK(!config_read_text("[url]\nregex='([[:wrong:]])'",&cfg));
    CHECK(!config_read_text("[url]\nregex='([[.ab.]])'",&cfg));
    CHECK(!config_read_text("['regex:bad']\nregex='([[=a=]-z])'",&cfg));
    CHECK(!config_read_text("[key-bindings]\npipe-selected=\"[save\\u0000other] F8\"",&cfg));
    CHECK(!config_read_text("[mouse-bindings]\npipe-scrollback=[\"[save\\u0000other] BTN_SIDE\"]",&cfg));
    CHECK(!config_read_text("[colors]\njump-labels='ffffff 112233 extra'",&cfg));
    CHECK(config_read_text("[key-bindings]\nunicode-input='F6'\n[colors-dark]\nsearch-box-match='102030 405060'\n"
        "search-box-no-match='ffffff ab2345'\n[colors-light]\nsearch-box-match='010203 040506'",&cfg));
    CHECK(!termole_shortcut(&cfg.shortcuts,'U',5) && termole_shortcut(&cfg.shortcuts,117,0)==ACTION_UNICODE_INPUT);
    CHECK(cfg.style.search_fg[0]==0x102030 && cfg.style.search_bg[0]==0x405060 && cfg.style.search_bg[1]==0xab2345);
    config_set_theme(&cfg,true);
    CHECK(cfg.style.search_fg[0]==0x010203 && cfg.style.search_bg[0]==0x040506 && !cfg.style.has_search_colors[1]);
    CHECK(!config_read_text("[colors]\nsearch-box-match='abcdef'",&cfg));
    CHECK(!config_read_text("[colors]\nsearch-box-no-match='abcdef 123456 extra'",&cfg));
    config_char path[128];
#ifdef _WIN32
    CHECK(local_directory("file://PC/D:/项目%20a%23b/","pc",path,128) && !wcscmp(path,L"D:\\项目 a#b\\"));
    CHECK(!local_directory("file:///D:/%22","pc",path,128));
    CHECK(!local_directory("file:///relative","pc",path,128));
#else
    CHECK(local_directory("file://PC/tmp/项目%20a%23b/","pc",path,128) && !strcmp(path,"/tmp/项目 a#b/"));
#endif
    const char *invalid_uri[]={"file://remote/C:/dir","file:////host/share","file:///D:/%00",
        "file:///D:/bad%","file:///D:/%ff","https://localhost/C:/dir","file:///D:/bad#fragment"};
    for (size_t i=0;i<sizeof invalid_uri/sizeof *invalid_uri;i++)
        CHECK(!local_directory(invalid_uri[i],"pc",path,128));
    CHECK(termole_shortcut(&cfg.shortcuts,'N',5)==ACTION_SPAWN_TERMINAL);
    CHECK(config_read_text("[key-bindings]\nspawn-terminal='F7'",&cfg));
    CHECK(!termole_shortcut(&cfg.shortcuts,'N',5) && termole_shortcut(&cfg.shortcuts,118,0)==ACTION_SPAWN_TERMINAL);
    CHECK(config_read_text("[main]\nfont-size-adjustment=0.75\nresize-keep-grid=false",&cfg));
    CHECK(!cfg.resize_keep_grid && cfg.step_unit==STEP_POINTS && cfg.font_step==0.75);
    const char *invalid_steps[]={"0","-1","'0px'","'nan%'","'%'","'10em'","false","32768","'0.5'"};
    for (unsigned i=0;i<sizeof invalid_steps/sizeof *invalid_steps;i++) {
        char invalid[96];
        snprintf(invalid,sizeof invalid,"[main]\nfont-size-adjustment=%s",invalid_steps[i]);
        CHECK(!config_read_text(invalid,&cfg));
    }
    CHECK(config_read_text("",&cfg) && cfg.resize_keep_grid && cfg.font_step==0.5);
    CHECK(termole_shortcut(&cfg.shortcuts,187,4)==ACTION_FONT_INCREASE);
    CHECK(termole_shortcut(&cfg.shortcuts,187,5)==ACTION_FONT_INCREASE);
    CHECK(termole_shortcut(&cfg.shortcuts,107,4)==ACTION_FONT_INCREASE);
    CHECK(termole_shortcut(&cfg.shortcuts,109,4)==ACTION_FONT_DECREASE);
    CHECK(termole_shortcut(&cfg.shortcuts,189,4)==ACTION_FONT_DECREASE);
    CHECK(termole_shortcut(&cfg.shortcuts,'0',4)==ACTION_FONT_RESET);
    CHECK(termole_shortcut(&cfg.shortcuts,96,4)==ACTION_FONT_RESET);
    CHECK(config_zoom_action(&cfg,ACTION_FONT_INCREASE,144,20));
    CHECK(termole_font_pixels(cfg.zoom,20,144)==31);
    CHECK(termole_font_pixels(cfg.zoom,20,96)>20.66666 && termole_font_pixels(cfg.zoom,20,96)<20.66667);
    CHECK(config_assign(&cfg,"main","font-size-adjustment","4px"));
    CHECK(config_zoom_action(&cfg,ACTION_FONT_INCREASE,144,20));
    CHECK(termole_font_pixels(cfg.zoom,20,144)==35);
    CHECK(termole_font_pixels(cfg.zoom,20,192)>45.333 && termole_font_pixels(cfg.zoom,20,192)<45.334);
    CHECK(config_assign(&cfg,"main","font-size-adjustment","7.5%"));
    CHECK(config_zoom_action(&cfg,ACTION_FONT_INCREASE,144,20));
    CHECK(termole_font_pixels(cfg.zoom,20,144)>37.624 && termole_font_pixels(cfg.zoom,20,144)<37.626);
    CHECK(config_zoom_action(&cfg,ACTION_FONT_DECREASE,144,20));
    CHECK(termole_font_pixels(cfg.zoom,20,144)>34.999 && termole_font_pixels(cfg.zoom,20,144)<35.001);
    CHECK(config_zoom_action(&cfg,ACTION_FONT_RESET,144,20));
    CHECK(termole_font_pixels(cfg.zoom,20,144)==30);
    CHECK(config_assign(&cfg,"main","font-size-adjustment","4px"));
    CHECK(config_zoom_action(&cfg,ACTION_FONT_INCREASE,96,20));
    CHECK(termole_font_pixels(cfg.zoom,20,96)==24);
    CHECK(termole_font_pixels(cfg.zoom,24,96)==28);
    CHECK(config_zoom_action(&cfg,ACTION_FONT_RESET,96,24));
    CHECK(config_assign(&cfg,"main","font-size-adjustment","32767px"));
    CHECK(config_zoom_action(&cfg,ACTION_FONT_DECREASE,144,20));
    CHECK(termole_font_pixels(cfg.zoom,20,144)==6);
    CHECK(!config_zoom_action(&cfg,ACTION_FONT_DECREASE,144,20));
    CHECK(config_zoom_action(&cfg,ACTION_FONT_INCREASE,144,20));
    CHECK(termole_font_pixels(cfg.zoom,20,144)==30);
    CHECK(config_zoom_action(&cfg,ACTION_FONT_INCREASE,144,20));
    CHECK(termole_font_pixels(cfg.zoom,20,144)==96);
    CHECK(!config_zoom_action(&cfg,ACTION_FONT_INCREASE,144,20));
    CHECK(config_zoom_action(&cfg,ACTION_FONT_RESET,144,20));
    CHECK(config_read_text("[main]\nfont-size-adjustment='7.5%'\n[key-bindings]\nfont-increase='F8'",&cfg));
    CHECK(cfg.step_unit==STEP_PERCENT && cfg.font_step==7.5);
    CHECK(!termole_shortcut(&cfg.shortcuts,187,4) && termole_shortcut(&cfg.shortcuts,119,0)==ACTION_FONT_INCREASE);
    CHECK(config_read_text("",&cfg));
    CHECK(background_opacity(cfg.effect,NULL)==1 && !cfg.effect.blur && cfg.effect.mode==ALPHA_DEFAULT);
    CHECK(!cfg.disable_bell_system && !cfg.allow_focused_notifications && !cfg.bell_visual &&
          !cfg.disable_notifications && config_flash(&cfg)==0x807f7f00u);
    CHECK(config_read_text("[colors-dark]\nalpha=0.25\nalpha-mode='matching'\nblur=true\n"
                           "[colors-light]\nalpha=0\nalpha-mode='all'",&cfg));
    CHECK(background_opacity(cfg.effect,NULL)==0.25f && cfg.effect.blur &&
          cfg.effect.mode==ALPHA_MATCHING && config_flash(&cfg)==0x807f7f00u);
    config_set_theme(&cfg,true);
    CHECK(background_opacity(cfg.effect,NULL)==0 && !cfg.effect.blur && cfg.effect.mode==ALPHA_ALL);
    config_set_theme(&cfg,false);
    const char *bad_alpha[]={"blur=1","alpha=-0.1","alpha=1.1","alpha=nan","alpha=inf",
                             "alpha='0.5'","alpha-mode='unknown'"};
    for (size_t i=0;i<sizeof bad_alpha/sizeof *bad_alpha;++i) {
        char text[96];
        snprintf(text,sizeof text,"[colors]\n%s",bad_alpha[i]);
        CHECK(!config_read_text(text,&cfg));
        CHECK(background_opacity(cfg.effect,NULL)==0.25f && cfg.effect.blur && cfg.effect.mode==ALPHA_MATCHING);
    }
    CHECK(config_read_text("[bell]\nsystem=false\nurgent=true\nvisual=true\nnotify=true\n"
        "command='cmd.exe /d /c exit 0'\ncommand-focused=true\n[desktop-notifications]\n"
        "inhibit-when-focused=false\nenabled=false\n[colors]\nflash='ff8800'\nflash-alpha=0.25\n"
        "[colors-light]\nflash='123456'\nflash-alpha=1",&cfg));
    CHECK(cfg.disable_bell_system && cfg.bell_urgent && cfg.bell_visual && cfg.bell_notify &&
          cfg.bell_command_focused && cfg.allow_focused_notifications && cfg.disable_notifications &&
          !strcmp(cfg.bell_command,"cmd.exe /d /c exit 0") && config_flash(&cfg)==0x40ff8800u);
    config_set_theme(&cfg,true);
    CHECK(config_flash(&cfg)==0xff123456u);
    config_set_theme(&cfg,false);
    const char *invalid_bell[]={"[bell]\nvisual='yes'","[desktop-notifications]\nunknown=true",
        "[colors]\nflash-alpha=-0.1","[colors]\nflash-alpha=1.01","[colors]\nflash-alpha=nan",
        "[bell]\nsystem=true\ncommand=false","[colors]\nflash='xxx'"};
    for (size_t i=0;i<sizeof invalid_bell/sizeof *invalid_bell;++i) {
        CHECK(!config_read_text(invalid_bell[i],&cfg));
        CHECK(config_flash(&cfg)==0x40ff8800u && cfg.disable_bell_system);
    }
    bell_state bell={0};
    cfg.bell_notify=false;
    cfg.bell_command_focused=false;
    CHECK(bell_update(&bell,&cfg,true,true,100)==BELL_REDRAW && bell.flash_until==250 && !bell.next_command);
    CHECK(!bell_update(&bell,&cfg,true,false,249));
    CHECK(bell_update(&bell,&cfg,false,false,250)==BELL_REDRAW && !bell.flash_until);
    CHECK(bell_update(&bell,&cfg,true,false,300)==(BELL_REDRAW|BELL_URGENT|BELL_COMMAND));
    CHECK(bell.next_command==1300 && bell.next==500);
    CHECK(bell_update(&bell,&cfg,true,false,500)==(BELL_REDRAW|BELL_URGENT));
    CHECK(bell.next_command==1300);
    cfg.bell_command_focused=true;
    CHECK(bell_update(&bell,&cfg,true,true,1300)==(BELL_REDRAW|BELL_COMMAND));
    CHECK(bell.next_command==2300);
    cfg.bell_notify=true;
    cfg.bell_command_focused=false;
    cfg.allow_focused_notifications=false;
    cfg.disable_notifications=false;
    bell=(bell_state){0};
    termole_shell_batch flash_only={.flash=1};
    bell_state independent={0};
    CHECK(alert_update(&independent,&cfg,&flash_only,false,100)==BELL_REDRAW);
    CHECK(independent.flash_until==150 && !independent.next && !independent.next_command);
    termole_shell_batch batch={.ring=1,.script_ring=1};
    unsigned effects=bell_update(&bell,&cfg,true,true,100);
    bell_filter(&bell,&cfg,&batch,effects,true,true,100);
    CHECK(!bell.next_command && !bell.next_notification && batch.script_start==1);
    batch=(termole_shell_batch){.ring=1,.script_ring=1};
    effects=bell_update(&bell,&cfg,true,false,300);
    bell_filter(&bell,&cfg,&batch,effects,false,true,300);
    CHECK(bell.next_command==1300 && bell.next_notification==1300 && bell.next==500);
    CHECK(batch.notification_count==1 && !batch.script_start && !strcmp(batch.notifications[0].body,"Terminal bell"));
    batch=(termole_shell_batch){.notification_count=1};
    bell_filter(&bell,&cfg,&batch,0,false,true,500);
    CHECK(batch.script_start==1 && bell.next_notification==1300);
    cfg.disable_notifications=true;
    batch=(termole_shell_batch){.notification_count=1};
    bell_filter(&bell,&cfg,&batch,0,false,true,1400);
    CHECK(batch.script_start==1 && bell.next_notification==1300);
    cfg.disable_notifications=false;
    batch=(termole_shell_batch){.notification_count=3};
    batch.notifications[0].visibility=2;
    bell_filter(&bell,&cfg,&batch,BELL_NOTIFY,false,true,1500);
    CHECK(batch.script_start==1 && batch.notification_count==2 && bell.next_notification==2500);
    cfg=(startup_config){0};
    CHECK(termole_shortcut(&cfg.shortcuts,'Z',5)==ACTION_PROMPT_PREV);
    CHECK(termole_shortcut(&cfg.shortcuts,'X',5)==ACTION_PROMPT_NEXT);
    CHECK(config_read_text("[key-bindings]\nprompt-prev='F11'\nprompt-next='F12'",&cfg));
    CHECK(!termole_shortcut(&cfg.shortcuts,'Z',5) && !termole_shortcut(&cfg.shortcuts,'X',5));
    CHECK(termole_shortcut(&cfg.shortcuts,122,0)==ACTION_PROMPT_PREV);
    CHECK(termole_shortcut(&cfg.shortcuts,123,0)==ACTION_PROMPT_NEXT);
    cfg=(startup_config){0};
    CHECK(!config_read_text("[key-bindings]\nnoop='Shift+Page_Up'",&cfg));
    CHECK(config_read_text("[key-bindings]\nscrollback-up-page='none'\nscrollback-down-page='F1'\n"
        "scrollback-up-line='F2'\nscrollback-down-line='F3'\nscrollback-up-half-page='F4'\n"
        "scrollback-down-half-page='F5'\nscrollback-home='F6'\nscrollback-end='F7'",&cfg));
    CHECK(!termole_shortcut(&cfg.shortcuts,33,1) && !termole_shortcut(&cfg.shortcuts,34,1));
    const int steps[]={27,-1,1,-13,13,-INT32_MAX,INT32_MAX};
    for (unsigned i=0;i<7;++i)
        CHECK(termole_scroll_delta(termole_shortcut(&cfg.shortcuts,112+i,0),27)==steps[i]);
    CHECK(termole_scroll_delta(ACTION_SCROLL_UP_HALF_PAGE,1)==-1);
    cfg=(startup_config){0};
    CHECK(!config_read_text("[text-bindings]\n'中文\\x00\\x1b[A\\xFF'='F7 Alt+K'\n'\\x03'='Control+Shift+C'",&cfg));
    CHECK(config_read_text("[text-bindings]\n'中文\\x00\\x1b[A\\xFF'='F7 Alt+K'\n'\\x03'='Control+Shift+C'\n"
                           "[key-bindings]\nclipboard-copy='none'",&cfg));
    const char expected[]="中文\0\033[A\xff";
    for (int i=0;i<2;++i) {
        unsigned action=termole_shortcut(&cfg.shortcuts,i ? 'K' : 118,i ? 2 : 0),size=0;
        const char *bytes=termole_shortcut_bytes(&cfg.shortcuts,action,&size);
        CHECK(bytes && size==sizeof expected-1 && !memcmp(bytes,expected,size));
    }
    CHECK(!config_read_text("[text-bindings]\nabc='F7'\ndef='F7'",&cfg));
    CHECK(!config_read_text("[text-bindings]\nabc='Control+F24 Control+R4'",&cfg));
    CHECK(!config_read_text("[text-bindings]\nabc='Super+Alt+m'\n[key-bindings]\nnoop='Mod4+Mod1+m'",&cfg));
    CHECK(config_read_text("[text-bindings]\nabc='F7'\nxyz='F8'\n'\\x61bc'='none'",&cfg));
    CHECK(!termole_shortcut(&cfg.shortcuts,118,0));
    unsigned size=0;
    const char *bytes=termole_shortcut_bytes(&cfg.shortcuts,termole_shortcut(&cfg.shortcuts,119,0),&size);
    CHECK(bytes && size==3 && !memcmp(bytes,"xyz",3));
    const char *bad_text[]={"","\\x","\\x0","\\x+1","\\xzz"};
    for (size_t i=0;i<sizeof bad_text/sizeof *bad_text;++i)
        CHECK(!config_assign(&cfg,"text-bindings",bad_text[i],"F9"));
    CHECK(cfg.shortcuts.count==1 && cfg.shortcuts.used==3);
    CHECK(termole_shortcut(&cfg.shortcuts,116,5)==ACTION_RELOAD);
    CHECK(!config_read_text("[key-bindings]\nquit='Shift+Control+F5'",&cfg));
    CHECK(config_read_text("[key-bindings]\ncolor-theme-toggle='F8 Control+Shift+t'\n"
        "quit='Alt+q'\nnoop='Control+F5'\nreload-config='Control+Shift+F6'\n"
        "color-theme-switch-dark='KP_Enter'\ncolor-theme-switch-light='Alt+question'",&cfg));
    CHECK(termole_shortcut(&cfg.shortcuts,'T',5)==ACTION_THEME_TOGGLE &&
          termole_shortcut(&cfg.shortcuts,119,0)==ACTION_THEME_TOGGLE &&
          termole_shortcut(&cfg.shortcuts,'Q',2)==ACTION_QUIT &&
          termole_shortcut(&cfg.shortcuts,116,4)==ACTION_NOOP &&
          termole_shortcut(&cfg.shortcuts,117,5)==ACTION_RELOAD &&
          !termole_shortcut(&cfg.shortcuts,116,5) &&
          termole_shortcut(&cfg.shortcuts,TERMOLE_KEYPAD_BASE+13,0)==ACTION_THEME_DARK &&
          termole_shortcut(&cfg.shortcuts,191,3)==ACTION_THEME_LIGHT);
    CHECK(config_read_text("[key-bindings]\nreload-config='none'\nnoop='Control+Shift+F5'",&cfg));
    CHECK(termole_shortcut(&cfg.shortcuts,116,5)==ACTION_NOOP);
    CHECK(!config_read_text("[key-bindings]\nnoop='Control+Shift+c'",&cfg));
    CHECK(!config_read_text("[key-bindings]\nquit='Control+Shift+v'",&cfg));
    unsigned mods=0;
    for (unsigned i=1;i<=14;++i) {
        char bank[16],function[16];
        snprintf(bank,sizeof bank,"%c%u",i<=10 ? 'L' : 'R',i<=10 ? i : i-10);
        snprintf(function,sizeof function,"F%u",i+10);
        CHECK(config_key(bank,&mods)==111+i+10 && config_key(bank,&mods)==config_key(function,&mods));
    }
    const char *invalid_keys[]={"L0","L01","L11","R0","R5","F25","KP_10","KP_Q","KP_"};
    for (size_t i=0;i<sizeof invalid_keys/sizeof *invalid_keys;++i) CHECK(!config_key(invalid_keys[i],&mods));
    CHECK(config_key("quoteleft",&mods)==config_key("grave",&mods));
    CHECK(config_key("quoteright",&mods)==config_key("apostrophe",&mods));
    CHECK(config_key("XF86AudioNext",&mods)==176);
    CHECK(config_key("XF86AudioPlay",&mods)==config_key("XF86AudioPlayPause",&mods));
    CHECK(config_key("Prior",&mods)==33 && config_key("Page_Up",&mods)==33);
    CHECK(config_key("Next",&mods)==34 && config_key("Page_Down",&mods)==34);
    CHECK(config_key("KP_Prior",&mods)==TERMOLE_KEYPAD_BASE+33 && config_key("KP_Page_Up",&mods)==TERMOLE_KEYPAD_BASE+33);
    CHECK(config_key("KP_Next",&mods)==TERMOLE_KEYPAD_BASE+34 && config_key("KP_Page_Down",&mods)==TERMOLE_KEYPAD_BASE+34);
    const char *aliases[]={"colon","plus","less","underscore","greater","question","asciitilde",
        "braceleft","bar","braceright","quotedbl","exclam","at","numbersign","dollar","percent",
        "asciicircum","ampersand","asterisk","parenleft","parenright","ISO_Left_Tab"};
    const unsigned keys[]={186,187,188,189,190,191,192,219,220,221,222,'1','2','3','4','5','6','7','8','9','0',9};
    for (size_t i=0;i<sizeof keys/sizeof *keys;++i) {
        mods=4;
        CHECK(config_key(aliases[i],&mods)==keys[i] && mods==5);
    }
    CHECK(!config_read_text("[key-bindings]\nprimary-paste='Alt+ISO_Left_Tab'",&cfg));
    CHECK(!config_read_text("[key-bindings]\nprimary-paste='Control+F24 Control+R4'",&cfg));
    CHECK(!config_read_text("[key-bindings]\nprimary-paste='Control+colon Control+Shift+semicolon'",&cfg));
    CHECK(!config_read_text("[key-bindings]\nprimary-paste='Control+question Control+Shift+slash'",&cfg));
    CHECK(config_read_text("[key-bindings]\nclipboard-copy='Return KP_Left KP_Decimal'\nclipboard-paste='KP_Enter Left period'",&cfg));
    CHECK(termole_shortcut(&cfg.shortcuts,13,0)==TERMOLE_SHORTCUT_COPY &&
          termole_shortcut(&cfg.shortcuts,TERMOLE_KEYPAD_BASE+13,0)==TERMOLE_SHORTCUT_PASTE);
    CHECK(termole_shortcut(&cfg.shortcuts,37,0)==TERMOLE_SHORTCUT_PASTE &&
          termole_shortcut(&cfg.shortcuts,TERMOLE_KEYPAD_BASE+37,0)==TERMOLE_SHORTCUT_COPY);
    CHECK(termole_shortcut(&cfg.shortcuts,TERMOLE_KEYPAD_BASE+45,1)==TERMOLE_SHORTCUT_PRIMARY);
    CHECK(termole_shortcut(&cfg.shortcuts,45,1)==TERMOLE_SHORTCUT_PRIMARY);
    CHECK(config_read_text("[main]\nselection-target='both'\n[key-bindings]\nclipboard-paste='Control+Shift+v Shift+Insert'",&cfg));
    CHECK(termole_shortcut(&cfg.shortcuts,45,1)==TERMOLE_SHORTCUT_PASTE &&
          termole_shortcut(&cfg.shortcuts,'V',5)==TERMOLE_SHORTCUT_PASTE);
    CHECK(config_read_text("[key-bindings]\nprimary-paste='none'",&cfg));
    CHECK(!termole_shortcut(&cfg.shortcuts,45,1));
    CHECK(config_read_text("[key-bindings]\nclipboard-paste='Control+Shift+c'\nclipboard-copy='Control+Shift+v Alt+F8'",&cfg));
    CHECK(termole_shortcut(&cfg.shortcuts,'C',5)==TERMOLE_SHORTCUT_PASTE &&
          termole_shortcut(&cfg.shortcuts,'V',5)==TERMOLE_SHORTCUT_COPY &&
          termole_shortcut(&cfg.shortcuts,119,2)==TERMOLE_SHORTCUT_COPY);
    CHECK(!config_read_text("[key-bindings]\nclipboard-copy='Control+Shift+v'",&cfg));
    CHECK(!config_read_text("[key-bindings]\nprimary-paste='Shift+Insert'\nclipboard-paste='Shift+Insert'",&cfg));
    CHECK(!config_read_text("[key-bindings]\nprimary-paste='Shift+Shift+Insert'",&cfg));
    CHECK(!config_read_text("[key-bindings]\nprimary-paste='F8'\nquit='F8'",&cfg));
    CHECK(termole_shortcut(&cfg.shortcuts,'C',5)==TERMOLE_SHORTCUT_PASTE);
    CHECK(config_read_text("[main]",&cfg) && cfg.osc52==OSC52_DISABLED);
    CHECK(config_read_text("[security]\nosc52='copy-enabled'",&cfg) && cfg.osc52==OSC52_COPY);
    CHECK(config_read_text("[security]\nosc52='paste-enabled'",&cfg) && cfg.osc52==OSC52_PASTE);
    CHECK(config_read_text("[security]\nosc52='enabled'",&cfg) && cfg.osc52==OSC52_ENABLED);
    CHECK(config_read_text("[security]\nosc52='disabled'",&cfg) && cfg.osc52==OSC52_DISABLED);
    CHECK(!config_read_text("[security]\nosc52='yes'",&cfg));
    CHECK(!config_read_text("[security]\nosc52=true",&cfg));
    CHECK(!config_read_text("[security]\nosc25='enabled'",&cfg));
    CHECK(config_read_text("[main]",&cfg) && cfg.selection_target==TERMOLE_SELECTION_PRIMARY);
    CHECK(config_read_text("[main]\nselection-target='both'",&cfg) && cfg.selection_target==TERMOLE_SELECTION_BOTH);
    CHECK(!config_read_text("[main]\nselection-target='invalid'",&cfg));
    CHECK(!config_read_text("[main]\nselection-target=false",&cfg));
    CHECK(cfg.selection_target==TERMOLE_SELECTION_BOTH);
    CHECK(config_read_text("[main]\nword-delimiters='。🦀'",&cfg));
    CHECK(!strcmp(config_word_delimiters(&cfg),"。🦀"));
    CHECK(!config_read_text("[main]\nword-delimiters=false",&cfg));
    CHECK(!strcmp(config_word_delimiters(&cfg),"。🦀"));
    CHECK(config_read_text("[main]\nword-delimiters=''",&cfg));
    CHECK(config_word_delimiters(&cfg) && !*config_word_delimiters(&cfg));
    CHECK(config_read_text("[main]",&cfg) && !config_word_delimiters(&cfg));
    CHECK(config_read_text("[main]\nbold-text-in-bright='palette-based'\n[colors]\ndim1='331122'\n"
                           "dim-blend-towards='white'\n[tweak]\ndim-amount=2\nbold-text-in-bright-amount=1.75",&cfg));
    CHECK(cfg.style.bold_bright==2 && cfg.style.dim_mask==2 && cfg.style.dim_palette[1]==0x331122 && cfg.style.dim_white);
    config_set_theme(&cfg,true);
    CHECK(!cfg.style.dim_mask && cfg.style.dim_white && cfg.style.bold_amount==1.75f && cfg.style.dim_amount==2);
    CHECK(config_read_text("[main]\nbold-text-in-bright=true",&cfg) && cfg.style.bold_bright==1);
    CHECK(!config_read_text("[tweak]\ndim-amount=-1",&cfg));
    CHECK(!config_read_text("[tweak]\ndim-amount=0.5",&cfg));
    CHECK(!config_read_text("[colors]\ndim-blend-towards='gray'",&cfg));
    CHECK(!config_read_text("[colors-light]\ndim8='123456'",&cfg));
    CHECK(config_read_text("[cursor]\nstyle='hollow'\nblink=true\nblink-rate=250\n"
                           "unfocused-style='none'\nunderline-thickness='3px'",&cfg));
    CHECK(config_cursor_code(&cfg)==7 && cfg.style.blink_ms==250 &&
          !cfg.style.unfocused_cursor && cfg.style.underline_thickness==3);
    CHECK(config_read_text("[cursor]\nblink-rate=2147483647\nunfocused-style='unchanged'",&cfg));
    CHECK(cfg.style.blink_ms==2147483647 && cfg.style.unfocused_cursor==2);
    CHECK(cfg.style.beam_points && cfg.style.beam==1.5f && !cfg.style.underline_points);
    CHECK(config_read_text("[cursor]\nbeam-thickness=2.25\nunderline-thickness='1.5px'",&cfg));
    CHECK(cfg.style.beam_points && cfg.style.beam==2.25f && cfg.style.underline_thickness==1.5f);
    CHECK(!config_read_text("[cursor]\nbeam-thickness=32768",&cfg));
    CHECK(!config_read_text("[cursor]\nbeam-thickness=0",&cfg));
    CHECK(!config_read_text("[cursor]\nbeam-thickness='-1px'",&cfg));
    CHECK(!config_read_text("[cursor]\nstyle='unknown'",&cfg));
    CHECK(!config_read_text("[cursor]\nunfocused-style='block'",&cfg));
    CHECK(!config_read_text("[cursor]\nblink=1",&cfg));
    CHECK(!config_read_text("[cursor]\nblink-rate=0",&cfg));
    CHECK(!config_read_text("[cursor]\nblink-rate=9",&cfg));
    CHECK(!config_read_text("[cursor]\nblink-rate=12.5",&cfg));
    CHECK(!config_read_text("[cursor]\nblink-rate=2147483648",&cfg));
    CHECK(config_read_text("[scrollback]\nindicator-position='fixed'\nindicator-format='历史'\n"
                           "[colors]\nscrollback-indicator='abcdef 123456'",&cfg));
    CHECK(cfg.style.indicator_position == TERMOLE_INDICATOR_FIXED &&
          !strcmp(cfg.style.indicator_format,"历史") && cfg.style.has_indicator_colors &&
          cfg.style.indicator_fg == 0xabcdef && cfg.style.indicator_bg == 0x123456);
    config_set_theme(&cfg,true);
    CHECK(cfg.style.indicator_position == TERMOLE_INDICATOR_FIXED &&
          !strcmp(cfg.style.indicator_format,"历史") && !cfg.style.has_indicator_colors);
    CHECK(!config_read_text("[scrollback]\nindicator-position='middle'",&cfg));
    CHECK(!config_read_text("[scrollback]\nindicator-format=\"a\\nb\"",&cfg));
    CHECK(!config_read_text("[colors]\nscrollback-indicator='abcdef'",&cfg));
    CHECK(!config_read_text("[colors]\nscrollback-indicator='abcdef 123456 000000'",&cfg));
    CHECK(config_read_text("[scrollback]\nindicator-format=''",&cfg) && !cfg.style.indicator_format[0]);
    CHECK(config_read_text("", &cfg) && cfg.scrollback_lines == 1000);
    CHECK(config_read_text("[scrollback]\nlines=0",&cfg) && !cfg.scrollback_lines);
    CHECK(config_read_text("[scrollback]\nlines=5000",&cfg) && cfg.scrollback_lines == 5000);
    CHECK(config_read_text("[scrollback]\nlines=4294967295",&cfg) && cfg.scrollback_lines == UINT32_MAX);
    CHECK(config_read_text("[scrollback]\nlines=9001.0",&cfg) && cfg.scrollback_lines == 9001);
    const char *invalid_lines[] = {"-1","0.5","nan","inf","4294967296","true","'10'"};
    for (size_t i=0; i<sizeof invalid_lines / sizeof *invalid_lines; ++i) {
        char snippet[80];
        snprintf(snippet,sizeof snippet,"[scrollback]\nlines=%s",invalid_lines[i]);
        CHECK(!config_read_text(snippet,&cfg) && cfg.scrollback_lines == 9001);
    }
    CHECK(config_read_text("[main]\ninitial-color-theme='light'\n[colors]\nbackground='001122'\n"
        "[colors-dark]\nregular1='ff0000'\n[colors-light]\nregular1='007700'\n"
        "[key-bindings]\ncolor-theme-toggle='F8'\nquit='F9'\nnoop='F10'\n"
        "[cursor]\nstyle='beam'\nblink=true",&cfg));
    CHECK(cfg.light && cfg.background == 0xffffff && cfg.style.palette[1] == 0x7700);
    CHECK(termole_shortcut(&cfg.shortcuts,120,0) == ACTION_QUIT && termole_shortcut(&cfg.shortcuts,121,0) == ACTION_NOOP);
    CHECK(config_theme_action(&cfg,termole_shortcut(&cfg.shortcuts,119,0)) && !cfg.light);
    CHECK(cfg.background == 0x1122 && cfg.style.palette[1] == 0xff0000);
    CHECK(cfg.style.cursor_shape == 1 && cfg.style.blink);
    CHECK(config_theme_action(&cfg,termole_shortcut(&cfg.shortcuts,119,0)) && cfg.light && cfg.initial_light);
    CHECK(!config_read_text("[main]\ninitial-color-theme='other'",&cfg));
    CHECK(!config_read_text("[colors-light]\nbackground='abc'",&cfg));
    CHECK(!config_read_text("[key-bindings]\ncolor-theme-toggle='F8'\nquit='F8'",&cfg));
    CHECK(config_read_text("[scrollback]", &cfg) && cfg.scroll_multiplier == 3);
    CHECK(config_read_text("[scrollback]\nmultiplier=0", &cfg) && cfg.scroll_multiplier == 0);
    CHECK(config_read_text("[scrollback]\nmultiplier=1000", &cfg) && cfg.scroll_multiplier == 1000);
    CHECK(config_read_text("[scrollback]\nmultiplier=1.5", &cfg) && cfg.scroll_multiplier == 1.5);
    const char *invalid[] = {"-1","1000.01","inf","nan","true","'2'"};
    for (size_t i = 0; i < sizeof invalid / sizeof *invalid; ++i) {
        char snippet[80];
        snprintf(snippet,sizeof snippet,"[scrollback]\nmultiplier=%s",invalid[i]);
        CHECK(!config_read_text(snippet,&cfg) && cfg.scroll_multiplier == 1.5);
    }
    CHECK(config_read_text("[mouse]", &cfg) && !cfg.disable_alternate_scroll);
    CHECK(config_read_text("",&cfg) && !cfg.hide_when_typing && !cfg.disable_alternate_scroll);
    CHECK(config_read_text("[mouse]\nhide-when-typing=true\nalternate-scroll-mode=false",&cfg));
    CHECK(cfg.hide_when_typing && cfg.disable_alternate_scroll);
    CHECK(!config_read_text("[mouse]\nhide-when-typing='yes'",&cfg) && cfg.hide_when_typing);
    CHECK(!config_read_text("[mouse]\nhide-when-typing=0",&cfg) && cfg.hide_when_typing);
    CHECK(config_read_text("[mouse]\nalternate-scroll-mode=false", &cfg) && cfg.disable_alternate_scroll);
    CHECK(!config_read_text("[mouse]\nalternate-scroll-mode=1", &cfg) && cfg.disable_alternate_scroll);
    CHECK(config_read_text("[mouse]\nalternate-scroll-mode=true", &cfg) && !cfg.disable_alternate_scroll);
    CHECK(!cfg.face_sizes.clip_glyphs);
    CHECK(config_read_text("[colors]\nsixel15='abcdef'\n[tweak]\nsixel=false",&cfg));
    CHECK(cfg.disable_sixel && cfg.sixel.mask==0x8000 && cfg.sixel.rgb[15]==0xabcdef);
    CHECK(!config_read_text("[tweak]\nsixel=1",&cfg));
    CHECK(!config_read_text("[colors]\nsixel16='abcdef'",&cfg));
    CHECK(!config_read_text("[colors]\nsixel='abcdef'",&cfg));
    CHECK(config_read_text("[colors-dark]\nsixel0='000000'\n[colors-light]\nsixel1='ff0044'",&cfg));
    CHECK(!cfg.disable_sixel && cfg.sixel.mask==1 && cfg.sixel.rgb[0]==0);
    config_set_theme(&cfg,true);
    CHECK(cfg.sixel.mask==2 && cfg.sixel.rgb[1]==0xff0044);
    config_set_theme(&cfg,false);
    CHECK(cfg.sixel.mask==1);
    CHECK(config_read_text("[tweak]\noverflowing-glyphs=false\ngrapheme-shaping=false",&cfg));
    CHECK(cfg.face_sizes.clip_glyphs && cfg.width_policy.disable_shaping);
    CHECK(!config_read_text("[tweak]\noverflowing-glyphs=1",&cfg) && cfg.face_sizes.clip_glyphs);
    CHECK(!config_read_text("[tweak]\noverflowing-glyphs='false'",&cfg) && cfg.face_sizes.clip_glyphs);
    CHECK(config_read_text("[tweak]\noverflowing-glyphs=true",&cfg) && !cfg.face_sizes.clip_glyphs);
    CHECK(config_read_text("[tweak]\ngrapheme-width-method='max'\ngrapheme-shaping=false", &cfg));
    CHECK(cfg.width_policy.method == 1 && cfg.width_policy.disable_shaping);
    CHECK(config_assign(&cfg, "tweak", "grapheme-width-method", "wcswidth"));
    CHECK(cfg.width_policy.method == 2);
    CHECK(!config_read_text("[tweak]\ngrapheme-width-method='wide'", &cfg));
    CHECK(!config_read_text("[tweak]\ngrapheme-width-method=1", &cfg));
    CHECK(!config_read_text("[tweak]\ngrapheme-shaping='yes'", &cfg));
    CHECK(config_read_text("[main]", &cfg));
    CHECK(!cfg.width_policy.method && !cfg.width_policy.disable_shaping);
    CHECK(config_read_text("[main]\nshell='test-shell --example'\nfont='Mono, Fallback:size=15'\n"
                    "initial-color-theme='light'\n[colors-light]\nbackground='f0f0f0'\n"
                    "[colors-dark]\nbackground='000000'\n[cursor]\nblink=true", &cfg));
    CHECK(!strcmp(cfg.shell, "test-shell --example") && !strcmp(cfg.family, "Mono"));
    CHECK(cfg.pixels == 20 && cfg.points == 15 && cfg.background == 0xf0f0f0);
    CHECK(!strcmp(cfg.families, "Mono,Fallback"));
    CHECK(config_assign(&cfg, "main", "font", " Cascadia Mono , Microsoft YaHei, Segoe UI Emoji:size=16"));
    CHECK(!strcmp(cfg.families, "Cascadia Mono,Microsoft YaHei,Segoe UI Emoji") && cfg.points == 16);
    CHECK(config_assign(&cfg, "main", "font", "Consolas") && cfg.points == 16);
    CHECK(config_assign(&cfg, "main", "font", "Consolas:pixelsize=18") && !cfg.points);
    CHECK(!config_read_text("[main]\nfont='Mono, ,Arial'", &cfg));
    CHECK(cfg.style.blink);
    /* v0.2.9 config.zig:2047, aliases and numeric slots share validation. */
    CHECK(config_read_text("[colors]\nregular0='123456'\nbright7='ff0000'\n255='002233'\n"
                           "selection-background='987654'", &cfg));
    CHECK(cfg.style.palette[0] == 0x123456 && cfg.style.palette[15] == 0xff0000);
    CHECK(cfg.style.palette[255] == 0x002233 && cfg.style.selection_bg == 0x987654);
    CHECK(cfg.style.palette_mask[7] == 0x80000000u);
    CHECK(config_assign(&cfg, "colors", "15", "00ff00") && cfg.style.palette[15] == 0x00ff00);
    CHECK(!config_read_text("[colors]\n256='010203'", &cfg));
    CHECK(!config_read_text("[colors]\nregular8='010203'", &cfg));
    CHECK(config_read_text("[main]\npad='8x8'\n[cursor]\nstyle='beam'\nbeam-thickness='1px'\n"
                           "blink=true\nblink-rate=600\n[colors-dark]\nregular0='000000'\n"
                           "bright4='61afef'\ncursor='282c34 ffffff'\nselection-background='5a6374'\n"
                           "[colors-light]\nbright4='123456'", &cfg));
    CHECK(cfg.style.palette_mask[0] == 0xffff && cfg.style.palette[0] == 0 && cfg.style.palette[12] == 0x61afef);
    CHECK(cfg.style.cursor_shape == 1 && cfg.style.beam == 1 && cfg.style.blink_ms == 600);
    CHECK(cfg.style.has_cursor && cfg.style.cursor_color == 0xffffff && cfg.style.cursor_text == 0x282c34);
    CHECK(cfg.style.pad_x == 8 && cfg.style.pad_y == 8 && cfg.style.selection_bg == 0x5a6374);
    CHECK(!config_read_text("[colors]\nregular0='xyzxyz'", &cfg));
    CHECK(!config_read_text("[main]\npad='2x-1'", &cfg));
    CHECK(!config_read_text("[cursor]\nblink='false'", &cfg));
    CHECK(config_read_text("", &cfg));
    CHECK(!cfg.style.pad_x && !cfg.style.blink);
    for (int light=0;light<2;++light) {
        config_set_theme(&cfg,light);
        CHECK(cfg.style.palette_mask[0]==0xffff && !memcmp(cfg.style.palette,standalone_ansi,sizeof standalone_ansi));
    }
    config_set_theme(&cfg,false);
#ifdef _WIN32
    CHECK(config_read_text("[main]\nopacity=10",&cfg) && cfg.opacity==10);
    CHECK(config_read_text("[main]\nopacity='100'",&cfg) && cfg.opacity==100);
    CHECK(!config_read_text("[main]\nopacity=9",&cfg));
    CHECK(!config_read_text("[main]\nopacity='101'",&cfg));
    CHECK(config_read_text("",&cfg));
#endif
    CHECK(cfg.columns == 80 && cfg.rows == 24);
    const unsigned default_cols=cfg.columns, default_rows=cfg.rows;
    CHECK(cfg.initial_mode==START_WINDOWED && termole_shortcut(&cfg.shortcuts,122,5)==ACTION_FULLSCREEN);
    CHECK(config_read_text("[main]\ninitial-window-mode='maximized'\n[key-bindings]\nfullscreen='F9'",&cfg));
    CHECK(cfg.initial_mode==START_MAXIMIZED && termole_shortcut(&cfg.shortcuts,120,0)==ACTION_FULLSCREEN);
    CHECK(!termole_shortcut(&cfg.shortcuts,122,5));
    CHECK(config_assign(&cfg,"main","initial-window-mode","fullscreen") && cfg.initial_mode==START_FULLSCREEN);
    CHECK(!config_assign(&cfg,"main","initial-window-mode","invalid") && cfg.initial_mode==START_FULLSCREEN);
    CHECK(!config_read_text("[main]\ninitial-window-mode='invalid'",&cfg));
    CHECK(config_read_text("[main]\ninitial-window-mode='windowed'",&cfg) && cfg.initial_mode==START_WINDOWED);
    CHECK(config_read_text("[main]\ninitial-window-size-pixels='1920x1080'",&cfg));
    CHECK(cfg.client_width==1920 && cfg.client_height==1080);
    CHECK(cfg.columns==default_cols && cfg.rows==default_rows);
    const char *bad_sizes[]={"","80","0x24","4x-1","1x","1x2x3","65536x1","1_2x3"," 1x2","32768x1"};
    for (size_t i=0;i<sizeof bad_sizes/sizeof *bad_sizes;i++) {
        CHECK(!config_assign(&cfg,"main","initial-window-size-pixels",bad_sizes[i]));
        CHECK(!config_assign(&cfg,"main","initial-window-size-chars",bad_sizes[i]));
        CHECK(cfg.client_width==1920 && cfg.client_height==1080);
    }
    for (int cells=0;cells<=1;++cells) {
        const char *key=cells ? "initial-window-size-chars" : "initial-window-size-pixels";
        const char *size=cells ? "75x28" : "1920x1080";
        CHECK(config_assign(&cfg,"main",key,size));
        config_grid(&cfg,0,17);
        CHECK(!cfg.client_width && !cfg.client_height && cfg.columns==(cells ? 75 : 80) && cfg.rows==17);
        CHECK(config_assign(&cfg,"main",key,size));
        config_grid(&cfg,61,0);
        CHECK(!cfg.client_width && !cfg.client_height && cfg.columns==61 && cfg.rows==(cells ? 28 : 24));
    }
    CHECK(!config_read_text("[main]\ninitial-window-size-chars='80x24\ninitial-window-size-pixels='720x400'",&cfg));
    CHECK(config_assign(&cfg,"main","initial-window-size-chars","93x27"));
    CHECK(!cfg.client_width && !cfg.client_height && cfg.columns==93 && cfg.rows==27);
    CHECK(config_read_text("[main]\ntitle='中文'\ninitial-window-size-chars='93x27'\n"
                    "font='Test Font:size=15'\n[colors]\nforeground='#abcdef'\nbackground='000000'", &cfg));
    CHECK(cfg.columns == 93 && cfg.rows == 27);
    CHECK(cfg.has_title && !strcmp(cfg.title, "中文"));
    CHECK(!strcmp(cfg.family, "Test Font") && cfg.pixels == 20);
    CHECK(cfg.has_foreground && cfg.foreground == 0xabcdef && cfg.has_background && !cfg.background);
    const char *bad[] = {"[main", "[main]\ntitle=7", "[main]\ntitle=\"a\\u0000b\"",
        "[main]\ninitial-window-size-chars='999999999999x30'",
        "[main]\ninitial-window-size-chars='0x30'", "[main]\nfont='A:pixelsize=120'",
        "[colors]\nbackground='GG1122'", "[main]\nunknown=1", "[unsupported]"};
    for (size_t i = 0; i < sizeof(bad)/sizeof(bad[0]); ++i) {
        CHECK(!config_read_text(bad[i], &cfg));
        CHECK(cfg.columns == 93 && cfg.foreground == 0xabcdef);
    }
    CHECK(config_read_text("[main]\nfont='Consolas:size=12'",&cfg) && !cfg.face_sizes.dpi_aware);
    termole_zoom plain={0};
    CHECK(termole_font_dpi(0,144,192)==144 && termole_face_em(&cfg.face_sizes,0,plain,144,0)==24);
    CHECK(config_read_text("[main]\ndpi-aware=true\nfont='Consolas:size=12'",&cfg));
    unsigned raw=termole_font_dpi(cfg.face_sizes.dpi_aware,144,192);
    CHECK(raw==192 && termole_face_em(&cfg.face_sizes,0,plain,raw,0)==32);
    CHECK(termole_font_dpi(1,144,47)==144 && termole_font_dpi(1,144,961)==144);
    CHECK(config_assign(&cfg,"main","font","Consolas:pixelsize=16"));
    CHECK(config_assign(&cfg,"main","font","Courier New"));
    CHECK(termole_face_em(&cfg.face_sizes,0,plain,raw,0)==16);
    CHECK(termole_face_em(&cfg.face_sizes,0,(termole_zoom){.points=1.5,.pixels=2},raw,0)==22);
    CHECK(!cfg.face_sizes.gamma_correct);
    CHECK(config_read_text("[main]\ngamma-correct-blending=true",&cfg) && cfg.face_sizes.gamma_correct);
    CHECK(!config_read_text("[main]\ngamma-correct-blending=1",&cfg));
    CHECK(!config_read_text("[main]\ngamma-correct-blending='true'",&cfg));
    CHECK(!config_read_text("[main]\ndpi-aware=1",&cfg));
    CHECK(!config_read_text("[main]\ndpi-aware='true'",&cfg));
    CHECK(config_read_text("[main]\nfont='Consolas:pixelsize=16'\ndpi-aware=true",&cfg));
    CHECK(cfg.face_sizes.dpi_aware && cfg.face_sizes.lists[0].faces[0].pixels==16);
    CHECK(config_read_text("[main]\nfont='TermenMissingFont:size=12, Consolas:pixelsize=18, Courier New:size=9'",&cfg));
    CHECK(!strcmp(cfg.families,"TermenMissingFont,Consolas,Courier New"));
    CHECK(cfg.points==12 && cfg.face_sizes.lists[0].faces[1].pixels==18 && cfg.face_sizes.lists[0].faces[2].points==9);
    CHECK(!config_assign(&cfg,"main","font","Consolas:size=10,Courier New:pixelsize=0"));
    CHECK(!strcmp(cfg.family,"TermenMissingFont") && cfg.face_sizes.lists[0].faces[2].points==9);
    CHECK(config_assign(&cfg,"main","font","Missing:pixelsize=96,Consolas:pixelsize=18"));
    CHECK(config_assign(&cfg,"main","font-size-adjustment","2px"));
    CHECK(config_zoom_action(&cfg,ACTION_FONT_INCREASE,144,20));
    CHECK(termole_face_em(&cfg.face_sizes,1,cfg.zoom,144,0)==29);
    CHECK(config_assign_bool(&cfg,"main.dpi-aware",true));
    CHECK(termole_face_em(&cfg.face_sizes,1,cfg.zoom,144,0)==20);
    CHECK(config_read_text("[main]\nfont='monospace:pixelsize=18'", &cfg));
    CHECK(!cfg.face_sizes.lists[0].faces[2].points && !cfg.face_sizes.lists[0].faces[1].pixels);
    CHECK(cfg.pixels == 18);
#ifdef _WIN32
#define FILE_NAME(s) L##s
#else
#define FILE_NAME(s) s
#endif
    CHECK(script_load_peer(NULL,FILE_NAME("window.js"),&cfg,NULL));
    CHECK(cfg.hide_when_typing && cfg.face_sizes.dpi_aware);
    CHECK(cfg.face_sizes.lists[1].faces[0].pixels==18.5 && cfg.face_sizes.lists[1].faces[0].weight==600);
    CHECK(!cfg.resize_keep_grid && cfg.font_step==0.75 && cfg.step_unit==STEP_POINTS);
    CHECK(cfg.columns == 93 && cfg.rows == 27 && cfg.pixels == 18);
    CHECK(cfg.background == 0x123456 && !strcmp(cfg.title, "Termen configuration test"));
    CHECK(!script_load_peer(NULL,FILE_NAME("modules-nul.js"),&cfg,NULL));
    CHECK(!script_load_peer(NULL,FILE_NAME("modules-dynamic-nul.js"),&cfg,NULL));
    CHECK(!script_load_peer(NULL,FILE_NAME("modules-missing.js"),&cfg,NULL));
#ifdef _WIN32
    CHECK(script_load_peer(NULL,FILE_NAME("modules-case.js"),&cfg,NULL));
#endif
    CHECK(!script_load_peer(NULL,FILE_NAME("invalid-config.js"),&cfg,NULL));
    CHECK(!strcmp(cfg.title, "Termen configuration test"));
    CHECK(!script_load_peer(NULL,FILE_NAME("timeout-config.js"),&cfg,NULL));
    CHECK(config_prepare(FILE_NAME("clipboard-swap.toml"),FILE_NAME("clipboard-swap.js"),NULL,&cfg));
    CHECK(termole_shortcut(&cfg.shortcuts,'C',5)==TERMOLE_SHORTCUT_PASTE);
    CHECK(termole_shortcut(&cfg.shortcuts,'V',5)==TERMOLE_SHORTCUT_COPY);
    CHECK(cfg.shortcuts.count==1 && cfg.shortcuts.used==3 && !memcmp(cfg.shortcuts.bytes,"xyz",3));
    CHECK(!config_prepare(FILE_NAME("clipboard-swap.toml"),NULL,&cfg,&cfg));
    CHECK(termole_shortcut(&cfg.shortcuts,'C',5)==TERMOLE_SHORTCUT_PASTE);
    CHECK(termole_shortcut(&cfg.shortcuts,'V',5)==TERMOLE_SHORTCUT_COPY);
    return 0;
}
