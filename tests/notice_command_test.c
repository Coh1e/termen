#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#include <termios.h>
#include <unistd.h>
#include <time.h>
#else
#include <windows.h>
#endif
#include <stdlib.h>
#include "notice_command.h"
#include "notice_png.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)
#define FEED(s,done,count) notice_feed(&r,s,sizeof(s)-1,done,count)

static int client(void)
{
#ifdef _WIN32
    CHECK(SetConsoleOutputCP(CP_UTF8));
    CHECK(SetConsoleMode(GetStdHandle(STD_INPUT_HANDLE),ENABLE_VIRTUAL_TERMINAL_INPUT));
    CHECK(SetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE),ENABLE_PROCESSED_OUTPUT|ENABLE_VIRTUAL_TERMINAL_PROCESSING));
#else
    struct termios mode;
    CHECK(!tcgetattr(0,&mode));
    mode.c_lflag &= ~(ECHO|ICANON);
    mode.c_cc[VMIN]=0;
    mode.c_cc[VTIME]=40;
    CHECK(!tcsetattr(0,TCSANOW,&mode));
#endif
#ifdef _WIN32
    unsigned id=GetCurrentProcessId();
#else
    unsigned id=(unsigned)getpid();
#endif
    printf(RED_UPLOAD "\033]99;i=job:g=red:d=0:a=-focus,report:c=1;Test title %u\a"
          "\033]99;i=job:p=body:d=0;body ${title}\a"
          "\033]99;i=job:p=buttons;First\u2028Second\a",id);
    fflush(stdout);
    for (const char *p="\033]99;i=job;2\033\\\033]99;i=job:p=close;\033\\";*p;++p) {
        char c=0;
#ifdef _WIN32
        DWORD n;
        CHECK(ReadFile(GetStdHandle(STD_INPUT_HANDLE),&c,1,&n,NULL) && n==1);
#else
        CHECK(read(0,&c,1)==1);
#endif
        if (c!=*p) return 256+(unsigned char)c;
    }
    char path[80];
    snprintf(path,sizeof path,"termen-notice-%u.done",id);
    for (int i=0;i<200;++i) {
        FILE *file=fopen(path,"rb");
        if (file) {
            int ok=fgetc(file)=='!';
            fclose(file);
            if (ok) return remove(path)!=0;
        }
#ifdef _WIN32
        Sleep(10);
#else
        nanosleep(&(struct timespec){0,10000000},NULL);
#endif
    }
    return 4;
}

int main(int argc,char **argv)
{
    if (argc==2 && !strcmp(argv[1],"--client")) return client();
    if (argc==3 && !strcmp(argv[1],"--close")) {
        unsigned id;
        CHECK(sscanf(argv[2],"%u",&id)==1);
        char path[80];
        snprintf(path,sizeof path,"termen-notice-%u.done",id);
        char saved[80],icon[1024];
        snprintf(saved,sizeof saved,"termen-notice-%u.path",id);
        FILE *record=fopen(saved,"r");
        CHECK(record && fgets(icon,sizeof icon,record) && !fclose(record) && !remove(saved));
        CHECK(!fopen(icon,"rb") && errno==ENOENT);
        FILE *file=fopen(path,"wx");
        CHECK(file && fputc('!',file)=='!' && !fclose(file));
        return 0;
    }
    if (argc>1 && !strcmp(argv[1],"--show")) {
        CHECK(argc==9 && !strncmp(argv[2],"Test title ",11) && !strcmp(argv[3],"body ${title}") &&
              !strcmp(argv[4],"0") && !strcmp(argv[5],"default:Activate") &&
              !strcmp(argv[6],"1:First") && !strcmp(argv[7],"2:Second"));
        FILE *png=fopen(argv[8],"rb");
        unsigned char bytes[128];
        CHECK(png && fread(bytes,1,sizeof bytes,png)==86 && !fclose(png));
        CHECK(!memcmp(bytes,"\x89PNG\r\n\x1a\n",8) && !memcmp(bytes+78,"IEND",4));
        char path[80];
        snprintf(path,sizeof path,"termen-notice-%s.path",argv[2]+11);
        FILE *record=fopen(path,"wx");
        CHECK(record && fputs(argv[8],record)>=0 && !fclose(record));
        CHECK(getenv("TERMOLE_HELPER_ENV") && !strcmp(getenv("TERMOLE_HELPER_ENV"),"test"));
        printf("id=%s\naction=",argv[2]+11);
        fflush(stdout);
#ifdef _WIN32
        Sleep(100);
#else
        nanosleep(&(struct timespec){0,100000000},NULL);
#endif
        fputs("2",stdout);
        return 0;
    }
    notice_reply r={0};
    CHECK(FEED("4294967296\n17\r\n3\naction=",false,2)==-1);
    CHECK(r.has_id && r.id==17 && FEED("2",true,2)==2);
    r=(notice_reply){0};
    char large[129];
    memset(large,'1',sizeof large);
    CHECK(notice_feed(&r,large,sizeof large,false,1)==-1);
    CHECK(FEED("default\nid=21\nxdgtoken=abc\ndefault\n",true,1)==0 && r.id==21);
    r=(notice_reply){0};
    CHECK(FEED("123\n1\n",false,1)==1 && r.id==123);
    CHECK(FEED("action=1\0junk\nid=4294967295\n0\n",true,2)==-1 && r.id==UINT32_MAX);
    static startup_config cfg;
    CHECK(config_lua_text("return { desktop_notifications = { command = 'tool ${title} ${replace-id} ${body}', close = 'tool --close=${id}', command_action_argument = '--button ${action-name}:${action-label}' } }",&cfg));
    static startup_config next;
    CHECK(config_assign(&cfg,"environment","CHANNEL","first"));
    next=cfg;
    CHECK(notice_same_backend(&cfg,&next));
    CHECK(config_assign(&next,"desktop-notifications","close","new-helper close"));
    CHECK(!notice_same_backend(&cfg,&next));
    next=cfg;
    CHECK(config_assign(&next,"environment","CHANNEL","second"));
    CHECK(!notice_same_backend(&cfg,&next));
    const char *bad[]={"${title} --show","tool ${invalid}","tool ${body","tool --arg=${action-argument}","tool ${id}"};
    for (unsigned i=0;i<sizeof bad/sizeof *bad;++i)
        CHECK(!config_assign(&cfg,"desktop-notifications","command",bad[i]));
    CHECK(!notice_validate("tool ${body}",NOTICE_CLOSE_CMD));
    CHECK(!notice_validate("--button ${id}",NOTICE_ACTION_ARG));
    termole_notification m={.title="${body} \"q\" \\",.button_count=2,.labels="Open\0中文",.label_offsets={0,5},
        .category="job",.sound_name="warn",.urgency=2,.timeout_ms=-1};
    launch_command cmd;
    CHECK(notice_expand(&cmd,&cfg,&m,"","",31,true));
    CHECK(!strcmp(cmd.line,"\"tool\" \"--close=31\""));
    launch_free(&cmd);
    CHECK(notice_expand(&cmd,&cfg,&m,"","",31,false));
    CHECK(!strcmp(cmd.argv[0],"tool") && !strcmp(cmd.argv[1],m.title) && !strcmp(cmd.argv[2],"31") &&
          !strcmp(cmd.argv[3],"") && !cmd.argv[4]);
    launch_free(&cmd);
    CHECK(config_assign(&cfg,"desktop-notifications","command","tool ${action-argument} ${category} "
        "${urgency} ${muted} ${sound-name} ${expire-time} ${window-title} ${icon} ${app-id}"));
    CHECK(notice_expand(&cmd,&cfg,&m,"Window title","icon file",0,false));
    const char *expected[]={"tool","--button","default:Activate","--button","1:Open","--button","2:中文",
        "job","critical","false","dialog-warning","-1","Window title","icon file","Termen"};
    for (unsigned i=0;i<sizeof expected/sizeof *expected;++i)
        CHECK(cmd.argv[i] && !strcmp(cmd.argv[i],expected[i]));
    CHECK(!cmd.argv[sizeof expected/sizeof *expected]);
    launch_free(&cmd);
    return 0;
}
