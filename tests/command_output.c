#include <termole/core.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define START "\033]133;C\a"
#define END "\033]133;D;0\a"
#define PROMPT "\033]133;A\a"
#define INPUT "\033]133;B\a"
#define REQUIRE(expr) do { if (!(expr)) { fprintf(stderr,"line %d: %s\n",__LINE__,#expr); exit(1); } } while (0)

static termole_vt *vt;

static void grid(int cols,int rows,int history)
{
    termole_vt_free(vt);
    REQUIRE(termole_vt_create_with_history(cols,rows,history,&vt)==TERMOLE_CORE_OK);
}

static void feed(const char *s)
{
    while (*s) {
        REQUIRE(termole_vt_feed(vt,s,1)==TERMOLE_CORE_OK);
        ++s;
    }
}

static void output(const char *expected)
{
    size_t length=99;
    termole_core_status status=termole_vt_command_output(vt,NULL,0,&length);
    if (!expected) {
        REQUIRE(status==TERMOLE_CORE_INVALID_STATE && length==0);
        return;
    }
    char buf[256];
    REQUIRE(status==TERMOLE_CORE_OUT_OF_SPACE && length<sizeof buf);
    REQUIRE(termole_vt_command_output(vt,buf,length,NULL)==TERMOLE_CORE_OUT_OF_SPACE);
    REQUIRE(termole_vt_command_output(vt,buf,length+1,NULL)==TERMOLE_CORE_OK);
    if (length!=strlen(expected) || strcmp(buf,expected)) {
        fprintf(stderr,"expected [%s], got [%s]\n",expected,buf);
        exit(1);
    }
}

static void count_title(void *data)
{
    ++*(unsigned *)data;
}

static void session_titles(void)
{
    grid(20,3,100);
    termole_vt *other=NULL;
    REQUIRE(termole_vt_create(20,3,&other)==TERMOLE_CORE_OK);
    unsigned first=0,second=0;
    termole_vt_callbacks hooks={.userdata=&first,.title_changed=count_title};
    REQUIRE(termole_vt_set_callbacks(vt,&hooks)==TERMOLE_CORE_OK);
    hooks.userdata=&second;
    REQUIRE(termole_vt_set_callbacks(other,&hooks)==TERMOLE_CORE_OK);
    char saved[32],title[32];
    feed("\033]2;项目");
    REQUIRE(!first && !second);
    feed("一\033\\");
    REQUIRE(first==1 && termole_vt_title(vt,saved,sizeof saved,NULL)==TERMOLE_CORE_OK);
    feed("\033]0;new\a");
    REQUIRE(first==2 && !strcmp(saved,"项目一"));
    REQUIRE(termole_vt_title(vt,title,sizeof title,NULL)==TERMOLE_CORE_OK && !strcmp(title,"new"));
    REQUIRE(!second && termole_vt_title(other,title,sizeof title,NULL)==TERMOLE_CORE_OK && !*title);
    feed("\033]2;\a");
    REQUIRE(first==3 && termole_vt_title(vt,title,sizeof title,NULL)==TERMOLE_CORE_OK && !*title);
    feed("\033]2;active\a" START "old output\033]133;D\a");
    REQUIRE(first==4);
    output("old output");
    feed("\033c");
    REQUIRE(first==5 && termole_vt_title(vt,title,sizeof title,NULL)==TERMOLE_CORE_OK && !*title);
    output(NULL);
    REQUIRE(!second);
    termole_vt_free(other);
    termole_vt_free(vt);
    vt=NULL;
}

static void prompt(int direction,const char *expected)
{
    char text[128];
    REQUIRE(termole_vt_scroll_prompt(vt,direction)==TERMOLE_CORE_OK);
    REQUIRE(termole_vt_text(vt,text,sizeof text,NULL)==TERMOLE_CORE_OK);
    if (strcmp(text,expected)) {
        fprintf(stderr,"prompt expected [%s], got [%s]\n",expected,text);
        exit(1);
    }
}

int command_output(int argc,char **argv)
{
    session_titles();
    grid(16,2,100);
    feed(PROMPT "first\r\noutput1\r\n" PROMPT "second\r\noutput2\r\nend");
    prompt(-1,"second\noutput2");
    REQUIRE(termole_vt_scroll(vt,-100)==TERMOLE_CORE_OK);
    prompt(1,"second\noutput2");

    grid(24,2,100);
    feed(PROMPT "first\r\nout\r\n" PROMPT "second\r\n\033]133;P;k=c\acontinued\r\n"
         INPUT "input\r\n" START "result\r\n\033]133;D\a" PROMPT "third");
    prompt(-1,"second\ncontinued");
    prompt(-1,"first\nout");
    prompt(-1,"first\nout");
    prompt(1,"second\ncontinued");
    prompt(1,"result\nthird");
    prompt(1,"result\nthird");

    grid(40,4,100);
    termole_shell_batch batch;
    feed(PROMPT);
    termole_vt_take_shell_events(vt,&batch);
    REQUIRE(!batch.count);
    termole_vt_reset_shell_events(vt,1);
    feed(PROMPT INPUT "\033]133;C;cmdline_url=echo%20%E4%B8%AD\aok\033]133;D;-9\a\033]133;D\a");
    termole_vt_take_shell_events(vt,&batch);
    REQUIRE(batch.count==5 && batch.items[0].kind==TERMOLE_PROMPT_START &&
            batch.items[1].kind==TERMOLE_INPUT_START && batch.items[2].kind==TERMOLE_COMMAND_START);
    REQUIRE(batch.items[2].length==strlen("echo 中") && !memcmp(batch.bytes,"echo 中",strlen("echo 中")));
    REQUIRE(batch.items[3].kind==TERMOLE_COMMAND_END && batch.items[3].has_exit_code &&
            batch.items[3].exit_code==-9 && !batch.items[4].has_exit_code);
    feed("\033c");
    for (int i=0;i<40;++i) feed(PROMPT);
    termole_vt_take_shell_events(vt,&batch);
    REQUIRE(batch.count==32);
    feed("\033]133;C;cmdline_url=%FF\a\033]133;D;2147483648;err=failure\a");
    termole_vt_take_shell_events(vt,&batch);
    REQUIRE(batch.count==2 && !batch.items[0].length && !batch.items[1].has_exit_code &&
            batch.items[1].length==7 && !memcmp(batch.bytes,"failure",7));
    feed("\033]133;C;cmdline=");
    for (int i=0;i<4096;++i) feed("x");
    feed("\a\033]133;D;0;err=lost\a");
    termole_vt_take_shell_events(vt,&batch);
    REQUIRE(batch.count==2 && batch.used==4096 && batch.items[0].length==4096 &&
            !batch.items[1].length && batch.items[1].has_exit_code && !batch.items[1].exit_code);
    feed(END);
    termole_vt_reset_shell_events(vt,0);
    termole_vt_take_shell_events(vt,&batch);
    REQUIRE(!batch.count);
    grid(30,4,100);
    feed("unmarked\r\n");
    output(NULL);
    feed(PROMPT "> " INPUT "first\r\n" START "old\r\n" END);
    feed(PROMPT "> " INPUT "second\r\n" START "new\r\nline\r\n" END PROMPT "> ");
    output("new\nline\n");
    feed(INPUT "empty\r\n" START END PROMPT "> ");
    output(NULL);

    const char *cases[][2]={
        {"abc\r\n","abc\n"},{"abc\r\n\r\n","abc\n\n"},{"\r\n","\n"},
        {"12345\r\n","12345\n"},{"1234567","1234567"},{"1234567\r\n","1234567\n"},
        {"1234567\r\nabc\r\n\r\n\r\n","1234567\nabc\n\n\n"},{"1234567\r","12345"},
        {"12345","12345"}
    };
    for (size_t i=0;i<sizeof cases/sizeof *cases;++i) {
        grid(5,3,100);
        feed(PROMPT "> " INPUT "x\r\n" START);
        feed(cases[i][0]);
        feed(END);
        output(cases[i][1]);
    }
    grid(12,3,100);
    feed(PROMPT "> " INPUT "cmd\r\n" START "one\r\ntwo\r\nthree\r\n末尾\033]133;D;0\033\\");
    feed("\r" PROMPT "overwritten\r\nprompt\r\n> " PROMPT "> ");
    output("one\ntwo\nthree\n末尾");
    feed(INPUT "cmd\r\n" START "next");
    output("one\ntwo\nthree\n末尾");
    feed(PROMPT "> ");
    output("next");

    grid(32,4,100);
    termole_vt_reset_shell_events(vt,1);
    feed(START "one\033]133;P;k=r\atwo\033]133;P;k=c\athree\033]133;P;k=s\afour\033]133;D\a");
    termole_vt_take_shell_events(vt,&batch);
    REQUIRE(batch.count==5);
    output("onetwothreefour");
    feed("\r" START "result" END "\r" PROMPT "prompt>\033]133;D\a");
    output("result");

    grid(5,2,100);
    feed("12345" START "abcdef" END);
    output("abcdef");
    feed("\r\n12345" START END);
    output(NULL);
    grid(5,4,100);
    feed("12345" START "\r\n" END);
    output("\n");
    feed("12345" START "\r\nabc\r\n" END);
    output("\nabc\n");
    feed("12345" START "abc");
    REQUIRE(termole_vt_resize(vt,12,4)==TERMOLE_CORE_OK);
    feed("def" END);
    output("abcdef");

    grid(32,6,100);
    feed("\033[?47h" START "alternate" END "\033[?47h");
    output("alternate");
    feed("\033[?47l");
    output(NULL);
    feed("\033[?47h");
    output(NULL);
    feed(START "another" END "\033[?1047l\033[?47h");
    output(NULL);
    grid(32,6,100);
    feed(START "previous" END "\r\n" START "before\033[?1049h");
    output(NULL);
    feed("\033[H" START "alternate" END);
    output("alternate");
    feed("\033[?1049l");
    output("previous");
    feed(" after" END);
    output("before after");
    feed("\033[?1049h");
    output(NULL);
    feed(START "unfinished\033[?1049l\033c");
    output(NULL);

    grid(10,2,1);
    feed(START "a\r\nb\r\nc\r\nd" END);
    output(NULL);
    feed("\r\n" START "ok" END "\r\nx\r\ny\r\nz");
    output("ok");
    termole_vt_free(vt);
    return 0;
}
