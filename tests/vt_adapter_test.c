/*
 * Contract tests for the C VT adapter (termole_core.h).
 *
 * The adapter is the stable boundary a UI can consume. These tests
 * pin text, attributes, wide cells, frame lifetime and error behavior without
 * touching the C++ Session.
 */
#include <termole/core.h>
#include "core/app_id.h"
#include "core/utf8_encode.h"
#include "notice_png.h"
#include <stdlib.h>
#include <termole/shortcuts.h>

#include <stdio.h>
#include <string.h>

static int failures = 0;

static void check(int condition, const char* what)
{
    if (condition) return;
    fprintf(stderr, "FAIL: %s\n", what);
    ++failures;
}

static void cell_text(const termole_frame* frame, uint16_t row, uint16_t column, char* out,
                      size_t capacity)
{
    size_t length = 0;
    out[0] = '\0';
    if (termole_cell_text(&frame->cells[(size_t)row * frame->columns + column], out, capacity,
                          &length) != TERMOLE_CORE_OK) {
        out[0] = '\0';
    }
}


typedef struct {
    char buffer[8192 + 1]; /* Full legacy reply capacity plus the test string terminator. */
    size_t length;
    int bells;
    int titles;
} callback_state;

static void on_write_pty(void* userdata, const void* data, size_t size)
{
    callback_state* state = userdata;
    if (size < sizeof(state->buffer) - state->length) {
        memcpy(state->buffer + state->length, data, size);
        state->length += size;
    }
}

static void on_bell(void* userdata) { ((callback_state*)userdata)->bells++; }
static void on_title(void* userdata) { ((callback_state*)userdata)->titles++; }
static void alert_bytes(termole_vt *vt,const char *data)
{
    for (; *data; ++data) check(termole_vt_feed(vt,data,1)==TERMOLE_CORE_OK,"alert fragment");
}

static void test_notice_icons(termole_vt *vt,termole_vt *peer)
{
    termole_shell_batch batch;
    alert_bytes(vt,RED_UPLOAD);
    termole_vt_take_shell_events(vt,&batch);
    check(!batch.notification_count,"icon upload does not notify");
    alert_bytes(peer,"\033]99;g=red;other\a");
    termole_vt_take_shell_events(peer,&batch);
    check(!vt_notice_icon(peer,0),"icon cache is session local");
    alert_bytes(vt,"\033]99;;plain\a\033]99;g=red;title\a");
    termole_vt_take_shell_events(vt,&batch);
    notice_icon *first=vt_notice_icon(vt,1);
    check(!vt_notice_icon(vt,0) && first && first->serial && first->size==86,"batch icon index");
    alert_bytes(vt,RED_UPLOAD);
    check(!vt_notice_icon(vt,1),"replacement invalidates serial");
    alert_bytes(vt,"\033]99;g=red;updated\a");
    termole_vt_take_shell_events(vt,&batch);
    notice_icon *second=vt_notice_icon(vt,0);
    check(first && second && first->serial!=second->serial && first->size==second->size &&
          !memcmp(first->png,second->png,first->size),"owned icon survives replacement");
    free(first);
    free(second);
    for (int i=0;i<8;++i) alert_bytes(vt,"\033]99;n=aW5mbw==;\a");
    alert_bytes(vt,"\033]99;g=red;evicted\a\033]99;p=icon:d=0;invalid\a\033]99;;fallback\a");
    termole_vt_take_shell_events(vt,&batch);
    check(batch.notification_count==2 && !vt_notice_icon(vt,0) && !vt_notice_icon(vt,1) &&
          !strcmp(batch.notifications[1].title,"fallback"),"evicted and invalid icon fallback");
    for (int i=0;i<2;++i) {
        alert_bytes(vt,"\033]99;g=alert:n=!!!:n=d2FybmluZw==:n=aW5mbw==;warning\a"
                       "\033]99;g=alert;repeat\a");
        termole_vt_take_shell_events(vt,&batch);
        first=vt_notice_icon(vt,0);
        second=vt_notice_icon(vt,1);
        check(first && second && !strcmp(first->symbol,"warning") && first->serial==second->serial,
              "first valid symbol and repeat lookup");
        free(first);
        free(second);
        alert_bytes(vt,i ? "\033c" : "\033[!p");
        check(!vt_notice_icon(vt,1),"reset invalidates icon");
        termole_vt_take_shell_events(vt,&batch);
    }
}

static void test_notice_controls(termole_vt *vt,termole_vt *peer)
{
    callback_state output={0};
    termole_vt_callbacks hooks={&output,on_write_pty,on_bell,on_title};
    termole_vt_set_callbacks(vt,&hooks);
    termole_shell_batch batch;
    const termole_notice_request *req=batch.requests;
    for (int i=0;i<9;++i) alert_bytes(vt,"\033]99;i=job;hello\a");
    alert_bytes(vt,"\033]99;i=job:p=close;\a");
    for (int i=0;i<64;++i) alert_bytes(vt,"\033]99;i=q:p=alive;\a");
    termole_vt_take_shell_events(vt,&batch);
    check(batch.request_count==73 && batch.notification_count==8 && req[8].action==TERMOLE_NOTICE_CLOSE &&
          req[8].length==3 && !memcmp(batch.control_ids+req[8].offset,"job",3) &&
          req[72].action==TERMOLE_NOTICE_ALIVE && batch.control_ids[req[72].offset]=='q',"independent control capacity");
    for (int i=0;i<130;++i) alert_bytes(vt,"\033]99;p=alive;\a");
    alert_bytes(vt,"\033]99;i=next;visible\a");
    termole_vt_take_shell_events(vt,&batch);
    check(batch.request_count==129 && req[128].action==TERMOLE_NOTICE_SHOW &&
          !strcmp(batch.notifications[req[128].offset].id,"next"),"control capacity leaves display slots");
    for (int i=0;i<65;++i) {
        alert_bytes(vt,"\033]99;i=");
        for (int j=0;j<128;++j) alert_bytes(vt,"a");
        alert_bytes(vt,":p=alive;\a");
    }
    alert_bytes(vt,"\033]99;p=alive;\a");
    termole_vt_take_shell_events(vt,&batch);
    check(batch.request_count==65 && batch.ids_used==8192 && req[63].length==128 &&
          req[63].offset==8064 && !req[64].length,"identifier cap leaves room for anonymous query");

    output.length=0;
    alert_bytes(vt,"\033]99;i=job:d=0;build\a\033]2;window\a\033]99;i=a:p=?;\a\033]99;i=one:p=alive;\033");
    alert_bytes(vt,"\\\033]99;i=b:p=?;\a\033]99;i=two:p=close;\a\033]99;i=three:p=alive;\a\033]99;i=c:p=?;\033\\");
    termole_vt_take_shell_events(vt,&batch);
    const char ordered[]="\033]99;i=a:p=?;p=title,body,?,close,alive,icon,buttons:a=focus,report:c=1:o=unfocused,invisible:u=0,1,2:w=1:s=system,silent,error,warn,warning,info,question\a"
                         "\033]99;i=one:p=alive;\033\\"
                         "\033]99;i=b:p=?;p=title,body,?,close,alive,icon,buttons:a=focus,report:c=1:o=unfocused,invisible:u=0,1,2:w=1:s=system,silent,error,warn,warning,info,question\a"
                         "\033]99;i=three:p=alive;\033\\"
                         "\033]99;i=c:p=?;p=title,body,?,close,alive,icon,buttons:a=focus,report:c=1:o=unfocused,invisible:u=0,1,2:w=1:s=system,silent,error,warn,warning,info,question\033\\";
    check(batch.request_count==3 && output.length==sizeof ordered-1 &&
          !memcmp(output.buffer,ordered,output.length),"interleaved query and control replies");
    alert_bytes(peer,"\033]99;i=job:p=body;other\a");
    termole_vt_take_shell_events(peer,&batch);
    check(batch.notification_count==1 && !*batch.notifications[0].title,"peer has no pending heading");
    alert_bytes(vt,"\033]99;i=job:p=body;ok;done\a\033]99;i=a:d=0;stale\a\033]99;i=b:p=body;new\a");
    termole_vt_take_shell_events(vt,&batch);
    check(batch.notification_count==2 && !strcmp(batch.notifications[0].title,"build") &&
          !strcmp(batch.notifications[0].body,"ok;done") && !*batch.notifications[1].title,
          "queries preserve pending parts, identifier change clears them");

    alert_bytes(vt,"\033]99;i=job:d=0:a=-focus,report:c=1;build\a\033]99;i=job:p=body;complete\a");
    termole_vt_take_shell_events(vt,&batch);
    termole_notification job=batch.notifications[0];
    check(batch.notification_count==1 && !job.focus && job.report_click && job.report_close,"carried actions");
    termole_vt_active_notification(vt,&job);
    output.length=0;
    alert_bytes(vt,"\033]99;i=q:p=alive;\a\033]99;i=other:p=close;\a\033]99;i=job:p=close;\a\033]99;p=alive;\a");
    termole_vt_take_shell_events(vt,&batch);
    const char closed[]="\033]99;i=q:p=alive;job\033\\\033]99;i=job:p=close;\033\\\033]99;i=0:p=alive;\033\\";
    check(batch.request_count==4 && output.length==sizeof closed-1 && !memcmp(output.buffer,closed,output.length),
          "only matching close clears active identifier");
    char reply[320];
    check(termole_notification_response(&job,1,0,reply) &&
          !strcmp(reply,"\033]99;i=job;\033\\\033]99;i=job:p=close;\033\\"),"activation before closure");
    alert_bytes(vt,"\033]99;i=job:d=0;old\a\033]99;i=job:p=close;\a\033]99;i=job;p\a");
    termole_vt_take_shell_events(vt,&batch);
    check(batch.notification_count==1 && batch.notifications[0].focus && !strcmp(batch.notifications[0].title,"p") &&
          !termole_notification_response(batch.notifications,1,0,reply),"close cancels partial message");
    alert_bytes(vt,"\033]99;i=before:p=alive;\a\033[!p\033]99;i=after:p=alive;\a\033[!p");
    termole_vt_take_shell_events(vt,&batch);
    check(batch.request_count==2 && !batch.reset_before[0] && batch.reset_before[1] && batch.reset_before[2],
          "soft reset boundaries");
    termole_vt_take_shell_events(vt,&batch);
    check(!batch.reset && !batch.reset_before[0] && !batch.request_count,"reset drained");
    termole_vt_set_callbacks(vt,NULL);
}

static void test_osc99(termole_vt *vt)
{
    termole_shell_batch batch;
    const termole_notification *msg=batch.notifications;
    alert_bytes(vt,"\033]99;i=x:d=0:f=b2xk:t=am9i;title\a"
                   "\033]99;i=x:p=body:f=5bel5YW3:f=/w==:t=AA==:t=!:t=ZG9uZQ;body\a");
    termole_vt_take_shell_events(vt,&batch);
    check(batch.notification_count==1 && !strcmp(msg->app_name,"工具") &&
          !strcmp(msg->category,"job,done"),"ignore malformed metadata without losing valid fields");
    alert_bytes(vt,"\033]99;i=x;new\a");
    termole_vt_take_shell_events(vt,&batch);
    check(batch.notification_count==1 && !*msg->app_name && !*msg->category,"reset metadata after completion");
    alert_bytes(vt,"\033]99;f=");
    for (int i=0;i<85;++i) alert_bytes(vt,"QUFB");
    alert_bytes(vt,":f=");
    for (int i=0;i<85;++i) alert_bytes(vt,"QUFB");
    alert_bytes(vt,"QQ==:t=");
    for (int i=0;i<85;++i) alert_bytes(vt,"QUFB");
    alert_bytes(vt,":t=Qg==;limit\a");
    termole_vt_take_shell_events(vt,&batch);
    check(batch.notification_count==1 && strspn(msg->app_name,"A")==255 &&
          strspn(msg->category,"A")==255,"metadata length limit");
    alert_bytes(vt,"\033]99;i=n1:d=0;标\a\033]99;i=n1:p=title:d=0;题\033\\\033]9;");
    for (int i=0;i<8193;++i) alert_bytes(vt,"x");
    alert_bytes(vt,"\a\033]777;notify;aborted\030");
    termole_vt_take_shell_events(vt,&batch);
    check(!batch.notification_count && !batch.ring,"wait for final notification packet");
    alert_bytes(vt,"\033]99;i=n1:p=body:e=1;5Lit5paH\033\\");
    termole_vt_take_shell_events(vt,&batch);
    check(batch.notification_count==1 && !strcmp(msg->title,"标题") && !strcmp(msg->body,"中文"),
          "joined title and base64 body");
    const char *bad[]={"\033]99;;abort\030","\033]99;e=1;!!!\a","\033]99;i=bad id:p=?;\a",
                       "\033]99;e=1;AA==\a","\033c"};
    for (int i=0;i<5;++i) {
        alert_bytes(vt,"\033]99;d=0;stale\a");
        alert_bytes(vt,bad[i]);
        termole_vt_take_shell_events(vt,&batch);
        check(!batch.notification_count && !batch.ring && batch.reset==(i==4),"discard corrupt OSC 99");
        alert_bytes(vt,"\033]99;p=body;ok\a");
        termole_vt_take_shell_events(vt,&batch);
        check(batch.notification_count==1 && !*msg->title && !strcmp(msg->body,"ok"),"no stale heading");
    }
    alert_bytes(vt,"\033]99;;");
    for (int i=0;i<8193;++i) alert_bytes(vt,"x");
    alert_bytes(vt,"\a\033]99;;ok\a");
    termole_vt_take_shell_events(vt,&batch);
    check(batch.notification_count==1 && !strcmp(msg->title,"ok"),"recover after overflow");
    alert_bytes(vt,"\033]99;i=x:a=report:c=1:d=0;choice\a"
                   "\033]99;i=x:p=buttons:d=0;A&B\u2028打开🦀\033\\"
                   "\033]99;i=x:p=buttons:e=1;5Lit5paH\a");
    termole_vt_take_shell_events(vt,&batch);
    check(batch.notification_count==1 && msg->button_count==3 && msg->report_click && msg->report_close &&
          !strcmp(msg->labels,"A&B") && !strcmp(msg->labels+msg->label_offsets[1],"打开🦀") &&
          !strcmp(msg->labels+msg->label_offsets[2],"中文"),"Unicode button chunks");
    char reply[320];
    check(termole_notification_response(msg,1,2,reply) &&
          !strcmp(reply,"\033]99;i=x;2\033\\\033]99;i=x:p=close;\033\\"),"one-based button reply");
    alert_bytes(vt,"\033]99;d=0;choice\a\033]99;p=buttons;bad\tlabel\a"
                   "\033]99;d=0;choice\a\033]99;p=buttons;");
    for (int i=0;i<256;++i) alert_bytes(vt,"x");
    alert_bytes(vt,"\a\033]99;d=0;choice\a");
    for (int i=0;i<8;++i) alert_bytes(vt,"\033]99;p=buttons:d=0;x\a");
    alert_bytes(vt,"\033]99;p=buttons;extra\a");
    termole_vt_take_shell_events(vt,&batch);
    check(!batch.notification_count,"reject invalid or excessive button labels");
    alert_bytes(vt,"\033]99;i=a:d=0:u=2:o=invisible:w=125:s=c3lzdGVt;urgent\a"
                   "\033]99;i=a:p=body;text\a\033]99;i=a;normal\a"
                   "\033]99;w=2147483648;overflow\a\033]99;w=-2;negative\a\033]99;u=3;bad\a");
    termole_vt_take_shell_events(vt,&batch);
    check(!termole_notification_allowed(msg,0,0,1) && termole_notification_allowed(msg,1,0,0) &&
          termole_notification_allowed(msg+1,0,1,1) && !termole_notification_allowed(msg+1,1,1,1),
          "visibility and focus policy");
    check(batch.notification_count==2 && msg->urgency==2 && msg->visibility==2 &&
          msg->timeout_ms==125 && !strcmp(msg->sound_name,"system") &&
          msg[1].urgency==1 && msg[1].timeout_ms==-1 && !msg[1].button_count,"display settings reset");
}

static void test_alerts(void)
{
    termole_vt *one=NULL,*two=NULL;
    check(termole_vt_create(40,4,&one)==TERMOLE_CORE_OK &&
          termole_vt_create(40,4,&two)==TERMOLE_CORE_OK,"alert terminals");
    if (!one || !two) return;
    termole_shell_batch batch;
    char app_id[TERMOLE_APP_ID_BYTES];
    callback_state app_reply={0};
    termole_vt_callbacks app_hooks={&app_reply,on_write_pty,on_bell,on_title};
    termole_vt_set_callbacks(one,&app_hooks);
    alert_bytes(one,"\033]176;Termen.项目\033\\");
    check(termole_vt_take_app_id(one,app_id) && !strcmp(app_id,"Termen.项目") &&
          !termole_vt_take_app_id(two,app_id) && !termole_vt_take_app_id(one,app_id),
          "OSC 176 fragmented UTF-8, session isolation and one-shot drain");
    alert_bytes(one,"\033]176;?\a\033]176;bad id\a\033]176;\xff\a\033]176;cancel\030");
    check(!app_reply.length && !termole_vt_take_app_id(one,app_id),"OSC 176 no query reply or invalid update");
    alert_bytes(one,"\033c");
    check(termole_vt_take_app_id(one,app_id) && !*app_id,"RIS restores configured app-id");
    alert_bytes(one,"\033]176;A\a\033]176;\a");
    check(termole_vt_take_app_id(one,app_id) && !*app_id,"OSC 176 explicit restore wins");
    alert_bytes(one,"\033]176;");
    for (int i=0;i<129;i++) alert_bytes(one,"x");
    alert_bytes(one,"\a\033]176;a\tb\a");
    check(!termole_vt_take_app_id(one,app_id),"OSC 176 rejects long IDs and controls");
    alert_bytes(one,"\033]176;A\a\033[!p");
    check(termole_vt_take_app_id(one,app_id) && !*app_id,"DECSTR restores pending app-id");
    termole_vt_set_callbacks(one,NULL);
    char uri[TERMOLE_DIRECTORY_URI_CAPACITY];
    check(termole_vt_directory_uri(one,uri,sizeof uri)==TERMOLE_CORE_INVALID_STATE,"directory initially absent");
    alert_bytes(one,"\033]7;file:///D:/my%20folder\033\\");
    check(termole_vt_directory_uri(one,uri,sizeof uri)==TERMOLE_CORE_OK && !strcmp(uri,"file:///D:/my%20folder"),"OSC 7 raw URI");
    check(termole_vt_directory_uri(one,uri,3)==TERMOLE_CORE_OUT_OF_SPACE && !*uri,"no truncated directory");
    check(termole_vt_directory_uri(two,uri,sizeof uri)==TERMOLE_CORE_INVALID_STATE,"directory session isolation");
    alert_bytes(one,"\033]7;file:///tmp/目录\a\033]7;bad\030");
    check(termole_vt_directory_uri(one,uri,sizeof uri)==TERMOLE_CORE_OK && !strcmp(uri,"file:///tmp/目录"),"UTF8 URI and cancellation");
    alert_bytes(one,"\033]7;\a");
    check(termole_vt_directory_uri(one,uri,sizeof uri)==TERMOLE_CORE_INVALID_STATE,"empty directory clears");
    alert_bytes(one,"\033[?1042l\033]22;point");
    alert_bytes(one,"er\a\033]55");
    termole_vt_take_shell_events(one,&batch);
    check(batch.pointer_shape==TERMOLE_POINTER_HAND && !batch.flash && !batch.ring,"fragmented OSC 22");
    alert_bytes(one,"5;\033\\");
    termole_vt_take_shell_events(one,&batch);
    check(batch.flash && !batch.ring && !batch.script_ring && !batch.notification_count &&
          batch.pointer_shape==TERMOLE_POINTER_HAND,"OSC 555 bypasses disabled BEL without ringing");
    termole_vt_take_shell_events(one,&batch);
    check(!batch.flash && batch.pointer_shape==TERMOLE_POINTER_HAND,"flash drains once and pointer persists");
    termole_vt_take_shell_events(two,&batch);
    check(!batch.flash && batch.pointer_shape==TERMOLE_POINTER_TEXT,"pointer and flash are local");
    alert_bytes(one,"\033]555;\030\033]5550;\a\033]22;ne-resize\a");
    termole_vt_take_shell_events(one,&batch);
    check(!batch.flash && batch.pointer_shape==TERMOLE_POINTER_NESW,"cancel and reject unrelated OSC");
    alert_bytes(one,"\033]22;\a\033]555\a");
    termole_vt_take_shell_events(one,&batch);
    check(batch.flash && batch.pointer_shape==TERMOLE_POINTER_TEXT,"empty shape and bare flash");
    alert_bytes(one,"\033]555;ignoredignoredignoredignoredignoredmore\a\033[?1042h");
    termole_vt_take_shell_events(one,&batch);
    check(batch.flash && !batch.ring,"ignore flash payload");
    alert_bytes(one,"\033]9;4;1;75\a\033]9;12;abc\a\033]777;other;ignored\a\033]9;unfinished\030");
    termole_vt_take_shell_events(one,&batch);
    check(!batch.ring && !batch.notification_count,"suppress Windows commands and canceled notifications");
    alert_bytes(one,"\033]9;标题;one;two\033\\\033]777;notify;标题;one;two\033\\\033]9;123\a");
    termole_vt_take_shell_events(one,&batch);
    check(batch.notification_count==3 && !batch.ring,"both simple formats and numeric title");
    for (int i=0;i<2;++i)
        check(!strcmp(batch.notifications[i].title,"标题") && !strcmp(batch.notifications[i].body,"one;two"),
              "only first semicolon separates heading");
    check(!strcmp(batch.notifications[2].title,"123") && !*batch.notifications[2].body,"no body");
    alert_bytes(one,"\a\a\033]777;notify;标题;mess");
    termole_vt_take_shell_events(one,&batch);
    check(batch.ring && !batch.script_ring && !batch.notification_count,"bell coalescing");
    alert_bytes(one,"age 🦀\a");
    termole_vt_take_shell_events(one,&batch);
    check(!batch.ring && batch.notification_count==1 && !strcmp(batch.notifications[0].title,"标题") &&
          !strcmp(batch.notifications[0].body,"message 🦀"),"fragment survives drain");
    termole_vt_take_shell_events(two,&batch);
    check(!batch.ring && !batch.notification_count,"notifications are local");
    alert_bytes(one,"\033]9;title;");
    for (int i=0;i<254;++i) alert_bytes(one,"a");
    alert_bytes(one,"🦀\033\\");
    termole_vt_take_shell_events(one,&batch);
    check(batch.notification_count==1 && strlen(batch.notifications[0].body)==254,"no partial surrogate");
    termole_vt_reset_shell_events(one,1);
    alert_bytes(one,"\a\033]9;stale\a\033]133;A\a\033c");
    termole_vt_take_shell_events(one,&batch);
    check(batch.reset && !batch.ring && !batch.notification_count && !batch.count,"RIS cancels pending alerts");
    callback_state replies={0};
    termole_vt_callbacks hooks={&replies,on_write_pty,on_bell,on_title};
    termole_vt_set_callbacks(one,&hooks);
    termole_vt_reset_shell_events(one,1);
    alert_bytes(one,"\a\033]9;old\a\033[5n\033]133;A\a");
    termole_vt_reset_shell_events(one,1);
    alert_bytes(one,"\a\033]9;new\a\033[5n\033]133;B\a");
    termole_vt_take_shell_events(one,&batch);
    check(batch.ring && batch.script_ring && batch.notification_count==2 && batch.script_start==1 &&
          !strcmp(batch.notifications[0].title,"old") && !strcmp(batch.notifications[1].title,"new") &&
          batch.count==1 && batch.items[0].kind==TERMOLE_INPUT_START &&
          replies.length==8 && !memcmp(replies.buffer,"\033[0n\033[0n",8),"reload preserves native replies and alerts");
    for (int i=0;i<10;++i) alert_bytes(one,"\033]9;next\a");
    termole_vt_take_shell_events(one,&batch);
    check(!batch.script_start && batch.notification_count==8,"new batch starts at zero and caps displays");
    test_osc99(one);
    test_notice_icons(one,two);
    test_notice_controls(one,two);
    termole_vt_free(one);
    termole_vt_free(two);
}

static void test_resize_fragments(void)
{
    termole_vt *vt=NULL;
    check(termole_vt_create(20,4,&vt)==TERMOLE_CORE_OK,"fragment terminal");
    if (!vt) return;
    callback_state output={0};
    termole_vt_callbacks hooks={&output,on_write_pty,on_bell,on_title};
    termole_vt_set_callbacks(vt,&hooks);
    alert_bytes(vt,"\033[3g\033]99;i=split;hel");
    termole_vt_resize(vt,20,5);
    alert_bytes(vt,"lo\a\t\033[6n\033[?737769$p");
    termole_shell_batch batch;
    termole_vt_take_shell_events(vt,&batch);
    check(batch.notification_count==1 && !strcmp(batch.notifications[0].title,"hello") &&
          !strcmp(output.buffer,"\033[1;9R\033[?737769;1$y"),"resize inside OSC");
    memset(&output,0,sizeof output);
    alert_bytes(vt,"\033[3g\033P7q#2");
    termole_vt_resize(vt,20,6);
    alert_bytes(vt,"\030\r\033[I\033[6n");
    check(!strcmp(output.buffer,"\033[1;9R"),"cancel DCS after resize");
    memset(&output,0,sizeof output);
    alert_bytes(vt,"\r\033[3g\xe4");
    termole_vt_resize(vt,20,7);
    alert_bytes(vt,"\xb8\xad\033[6n\t\033[6n");
    check(!strcmp(output.buffer,"\033[1;3R\033[1;9R"),"resize inside UTF-8");
    termole_vt_free(vt);
}

static void test_window_reports(void)
{
    termole_vt *vt=NULL;
    check(!termole_vt_create(40,10,&vt),"window terminal");
    if (!vt) return;
    callback_state output={0};
    termole_vt_callbacks hooks={&output,on_write_pty,on_bell,on_title};
    termole_vt_set_callbacks(vt,&hooks);
    check(!termole_vt_resize_grid(vt,40,10,9,17),"window grid");
    termole_vt_window_pixels(vt,(termole_window_pixels){388,201,1920,1080});
    termole_vt_visibility(vt,1);
    const char queries[]="\033[11t\033[13t\033[13;2t\033[14t\033[14;2t\033[15t\033[16t\033[18t\033[19t";
    const char expected[]="\033[1t\033[3;0;0t\033[3;0;0t\033[4;170;360t\033[4;201;388t"
                          "\033[5;1080;1920t\033[6;17;9t\033[8;10;40t\033[9;63;213t";
    check(!termole_vt_feed(vt,queries,sizeof queries-1) && !strcmp(output.buffer,expected),"window dimensions");
    memset(&output,0,sizeof output);
    alert_bytes(vt,queries);
    check(!strcmp(output.buffer,expected),"fragmented window queries");
    memset(&output,0,sizeof output);
    termole_vt_visibility(vt,0);
    termole_vt_window_pixels(vt,(termole_window_pixels){388,201,0,0});
    alert_bytes(vt,"\033[15t\033[18t\033[19t\033[14;2t");
    check(!strcmp(output.buffer,"\033[5;0;0t\033[8;10;40t\033[9;0;0t\033[4;201;388t"),"unknown monitor");
    memset(&output,0,sizeof output);
    termole_vt_window_pixels(vt,(termole_window_pixels){388,201,1440,900});
    alert_bytes(vt,"\033c\033[11t\033[14;2t\033[15t\033[19t");
    check(!strcmp(output.buffer,"\033[2t\033[4;201;388t\033[5;900;1440t\033[9;52;160t"),"move and reset");
    memset(&output,0,sizeof output);
    alert_bytes(vt,"\033[14;1t\033[13;9t\033[15\030t\033[21t");
    check(!output.length,"invalid and cancelled window queries");
    termole_vt_free(vt);
}

static void test_invalid_geometry(void)
{
    termole_vt *vt = NULL;
    check(!termole_vt_create(10, 2, &vt), "geometry terminal");
    if (!vt) return;
    callback_state output = {0};
    termole_vt_callbacks hooks = {&output, on_write_pty, on_bell, on_title};
    termole_vt_set_callbacks(vt, &hooks);
    check(!termole_vt_resize_grid(vt, 10, 2, 9, 17), "initial geometry");
    alert_bytes(vt, "ok\033[?2048h");
    memset(&output, 0, sizeof output);

    /* Cell dimensions are uint16_t here. Even their maximum product with
       a grid dimension fits uint32_t. Exercise the largest legal width
       and reject a half-specified pixel size without changing the grid. */
    check(termole_vt_resize_grid(vt, 10, 1, UINT16_MAX, 0) == TERMOLE_CORE_INVALID_ARGUMENT &&
          termole_vt_resize_grid(vt, 10, 1, 0, 1) == TERMOLE_CORE_INVALID_ARGUMENT &&
          termole_vt_resize_grid(vt, 0, 1, 8, 16) == TERMOLE_CORE_INVALID_ARGUMENT &&
          !output.length, "invalid geometry emits no resize");
    alert_bytes(vt, "\033[18t\033[16t\033[6n");
    check(!strcmp(output.buffer, "\033[8;2;10t\033[6;17;9t\033[1;3R"),
          "invalid geometry preserves grid, pixels and cursor");
    memset(&output, 0, sizeof output);
    check(!termole_vt_resize_grid(vt, 10, 2, UINT16_MAX, 1) &&
          !termole_vt_resize_grid(vt, 20, 4, 8, 16) &&
          !strcmp(output.buffer, "\033[48;2;10;2;655350t\033[48;4;20;64;160t"),
          "pixel arithmetic and resize recovery");
    char text[64] = {0};
    size_t len = 0;
    check(!termole_vt_text_at(vt, -1, text, sizeof text, &len) &&
          len == 2 && !strcmp(text, "ok"), "invalid geometry preserves document");
    termole_vt_free(vt);
}

static void test_size_replies(void)
{
    termole_vt *vt=NULL;
    check(!termole_vt_create(40,10,&vt),"size terminal");
    if (!vt) return;
    callback_state output={0};
    termole_vt_callbacks hooks={&output,on_write_pty,on_bell,on_title};
    termole_vt_set_callbacks(vt,&hooks);
    check(!termole_vt_resize_grid(vt,40,10,9,17),"set initial pixels");
    alert_bytes(vt,"\033[6n\033[c\033[?204");
    check(!strcmp(output.buffer,"\033[1;1R\033[?62;4;22;28c"),"ordered CPR and device attributes");
    memset(&output,0,sizeof output);
    alert_bytes(vt,"8h\033[?1042$p\033[14t\033[16t\033[18t\033[19t");
    check(!strcmp(output.buffer,"\033[48;10;40;170;360t\033[?1042;1$y\033[4;170;360t"
                                "\033[6;17;9t\033[8;10;40t\033[9;0;0t"),"ordered size reports");
    memset(&output,0,sizeof output);
    check(!termole_vt_resize_grid(vt,60,20,10,18) && !termole_vt_resize_grid(vt,60,20,10,18) &&
          !termole_vt_resize_grid(vt,60,20,11,18),"grid and pixel-only changes");
    check(!strcmp(output.buffer,"\033[48;20;60;360;600t\033[48;20;60;360;660t"),"only changed sizes");
    memset(&output,0,sizeof output);
    alert_bytes(vt,"\033[?2048l");
    check(!termole_vt_resize_grid(vt,1,1,1,1) && !output.length,"disable size report");
    alert_bytes(vt,"\033c\033[18t");
    check(!strcmp(output.buffer,"\033[8;1;1t"),"reset preserves grid");
    memset(&output,0,sizeof output);
    for (int i=0;i<1023;++i) alert_bytes(vt,"\033[16t");
    check(output.length==8184,"one cell report fits before the sink limit");
    alert_bytes(vt,"\033[16t");
    check(output.length==8192,"last whole report fills the legacy sink");
    for (int i=1024;i<1100;++i) alert_bytes(vt,"\033[16t");
    check(output.length==8192 && !output.buffer[8192],"bounded whole replies in callback sink");
    for (size_t i=0;i<output.length;i+=8)
        check(!memcmp(output.buffer+i,"\033[6;1;1t",8),"intact cell report");
    memset(&output,0,sizeof output);
    alert_bytes(vt,"\033[18t");
    check(!strcmp(output.buffer,"\033[8;1;1t"),"next report after draining a full sink");
    termole_vt_free(vt);
}

static void split_queries(const char *input,const char *expected,int titles)
{
    size_t length=strlen(input);
    for (size_t split=0;split<=length;++split) {
        termole_vt *vt=NULL;
        check(termole_vt_create(20,3,&vt)==TERMOLE_CORE_OK,"split query terminal");
        if (!vt) return;
        callback_state output={0};
        termole_vt_callbacks hooks={&output,on_write_pty,on_bell,on_title};
        termole_vt_set_callbacks(vt,&hooks);
        check(termole_vt_feed(vt,input,split)==TERMOLE_CORE_OK &&
              termole_vt_feed(vt,input+split,length-split)==TERMOLE_CORE_OK,"split query input");
        check(output.length==strlen(expected) && !memcmp(output.buffer,expected,output.length),
              "interrupted CSI or DEL changed reply");
        if (titles) {
            char title[32];
            check(termole_vt_title(vt,title,sizeof title,NULL)==TERMOLE_CORE_OK &&
                  !strcmp(title,"outer"),"DEL preserves title stack");
            alert_bytes(vt,"\033[2\1772\030t\033[2\1772\032t\033]2;last\a\033[23;2t");
            check(termole_vt_title(vt,title,sizeof title,NULL)==TERMOLE_CORE_OK &&
                  !strcmp(title,"last"),"CAN and SUB cancel title pushes");
        }
        termole_vt_free(vt);
    }
}

static void interrupted_queries(void)
{
    const char *prefix[]={"\033[38:2:1:2","\033[5 ","\033[?1:2","\033[=","\033(","\033[?9999$"};
    for (size_t i=0;i<sizeof prefix/sizeof *prefix;++i) {
        char input[64];
        snprintf(input,sizeof input,"%s\033[?1036l\033[?1036$p",prefix[i]);
        split_queries(input,"\033[?1036;2$y",0);
    }
    split_queries("\033]2;outer\a\033\177[22;2t\033]2;inner\a\033[2\1773;2t"
                  "\033[\177?1036l\033[?1036$\177p\033[1\1773t","\033[?1036;2$y\033[3;0;0t",1);
    termole_vt *vt=NULL;
    check(termole_vt_create(20,3,&vt)==TERMOLE_CORE_OK,"string interruption terminal");
    if (!vt) return;
    callback_state output={0};
    termole_vt_callbacks hooks={&output,on_write_pty,on_bell,on_title};
    termole_vt_set_callbacks(vt,&hooks);
    alert_bytes(vt,"\033[38:2::1:2:3m\033(B\033[5 q\033[?9999$p");
    check(!strcmp(output.buffer,"\033[?9999;0$y"),"CSI tails terminate before query");
    memset(&output,0,sizeof output);
    alert_bytes(vt,"\033[38:2:\033]2;[?1036l\a\033(\033Pignored[?1036l\033\\\033[?1036$p");
    char title[32];
    check(termole_vt_title(vt,title,sizeof title,NULL)==TERMOLE_CORE_OK &&
          !strcmp(title,"[?1036l") && !strcmp(output.buffer,"\033[?1036;1$y"),
          "OSC and DCS payloads do not change modes");
    termole_vt_free(vt);
}

static void independent_screens(void)
{
    termole_vt *a=NULL,*b=NULL;
    check(termole_vt_create(8,2,&a)==TERMOLE_CORE_OK && termole_vt_create(8,2,&b)==TERMOLE_CORE_OK,
          "independent sessions");
    char text[64];
    if (a && b) {
        alert_bytes(a,"primary\033[?1049h\033[Htui");
        alert_bytes(b,"separate");
        check(termole_vt_text_at(a,0,text,sizeof text,NULL)==TERMOLE_CORE_OK && !strcmp(text,"tui"),"alternate text");
        alert_bytes(a,"\033[?1049l");
        check(termole_vt_text_at(a,0,text,sizeof text,NULL)==TERMOLE_CORE_OK && !strcmp(text,"primary"),"primary text restored");
        check(termole_vt_text_at(b,0,text,sizeof text,NULL)==TERMOLE_CORE_OK && !strcmp(text,"separate"),"unrelated terminal preserved");
    }
    termole_vt_free(a);
    termole_vt_free(b);
}

/* v0.1.1 spikes/core/minimal. Printable input goes through the encoder
   used by the native view rather than through the VT output parser. */
static void minimal_probe(void)
{
    termole_vt *vt=NULL;
    if (termole_vt_create(20,4,&vt)!=TERMOLE_CORE_OK) {
        check(0,"minimal probe grid");
        return;
    }
    const char first[]="hello\033[31m red\033[0m\r\n";
    char text[128]={0};
    check(termole_vt_feed(vt,first,sizeof first-1)==TERMOLE_CORE_OK &&
          termole_vt_text(vt,text,sizeof text,NULL)==TERMOLE_CORE_OK &&
          !strcmp(text,"hello red"),"minimal probe first line");
    const char alt[]="\033[?1049hALT";
    termole_modes modes={0};
    check(termole_vt_feed(vt,alt,sizeof alt-1)==TERMOLE_CORE_OK &&
          termole_vt_modes(vt,&modes)==TERMOLE_CORE_OK && modes.alternate_screen,
          "minimal probe alternate");
    const char restore[]="\033[?1049l";
    check(termole_vt_feed(vt,restore,sizeof restore-1)==TERMOLE_CORE_OK &&
          termole_vt_modes(vt,&modes)==TERMOLE_CORE_OK && !modes.alternate_screen,
          "minimal probe primary");
    char encoded[12];
    size_t n=0;
    for (int ch='a';ch<='c';ch++) n+=termole_utf8_encode(ch,encoded+n);
    check(n==3 && !memcmp(encoded,"abc",3),"minimal probe printable input");
    const char wide[]="\r\n中文";
    termole_cell cell={0};
    check(termole_vt_feed(vt,wide,sizeof wide-1)==TERMOLE_CORE_OK &&
          termole_vt_text(vt,text,sizeof text,NULL)==TERMOLE_CORE_OK &&
          !strcmp(text,"hello red\n\n中文") &&
          termole_vt_cell(vt,2,0,&cell)==TERMOLE_CORE_OK && cell.width==2,
          "minimal probe restored text and CJK width");
    termole_vt_free(vt);
}

int vt_adapter_test(int argc,char **argv)
{
    minimal_probe();
    interrupted_queries();
    independent_screens();
    test_window_reports();
    test_invalid_geometry();
    test_size_replies();
    test_resize_fragments();
    test_alerts();
    /* Invalid arguments. */
    check(termole_vt_create(0, 1, NULL) == TERMOLE_CORE_INVALID_ARGUMENT,
          "null out_vt is rejected");
    termole_vt* vt = NULL;
    check(termole_vt_create(0, 1, &vt) == TERMOLE_CORE_INVALID_ARGUMENT,
          "zero columns is rejected");
    check(termole_vt_create(10, 2, &vt) == TERMOLE_CORE_OK, "create 10x2");
    check(vt != NULL, "vt handle");
    check(termole_vt_feed(vt, NULL, 1) == TERMOLE_CORE_INVALID_ARGUMENT,
          "NULL data with size is rejected");
    check(termole_vt_resize(vt, 0, 2) == TERMOLE_CORE_INVALID_ARGUMENT,
          "zero resize is rejected");
    termole_vt_free(vt);
    termole_vt_free(NULL);

    /* v0.2.9 window.zig scrollback binding sequence outside search. */
    check(termole_vt_create(20,4,&vt)==TERMOLE_CORE_OK,"scrollback grid");
    const char scroll_input[]="a\r\nb\r\nc\r\nd\r\ne\r\nf\r\ng\r\nh\r\ni\r\nj\r\nk\r\nl";
    check(termole_vt_feed(vt,scroll_input,sizeof scroll_input-1)==TERMOLE_CORE_OK,"scrollback input");
    const unsigned scroll_actions[]={ACTION_SCROLL_END,ACTION_SCROLL_DOWN_LINE,ACTION_SCROLL_UP_PAGE,
        ACTION_SCROLL_UP_LINE,ACTION_SCROLL_DOWN_LINE,ACTION_SCROLL_UP_HALF_PAGE,
        ACTION_SCROLL_DOWN_HALF_PAGE,ACTION_SCROLL_HOME,ACTION_SCROLL_UP_LINE,
        ACTION_SCROLL_DOWN_PAGE,ACTION_SCROLL_END};
    const char expected_top[]="iiedeceaaei";
    for (unsigned i=0;i<sizeof expected_top-1;++i) {
        const termole_frame *visible=NULL;
        char top[8]={0};
        check(termole_vt_scroll(vt,termole_scroll_delta(scroll_actions[i],4))==TERMOLE_CORE_OK,"scroll action");
        if (termole_vt_frame(vt,&visible)==TERMOLE_CORE_OK && visible && visible->cells)
            cell_text(visible,0,0,top,sizeof top);
        check(top[0]==expected_top[i],"scrollback viewport boundary");
    }
    termole_vt_free(vt);

    /* window.zig:10749. Continuation and command markers are not prompts. */
    check(termole_vt_create(20,4,&vt)==TERMOLE_CORE_OK,"prompt grid");
    const char prompts[]="\033]133;A\aa\r\nb\r\n\033]133;A\ac\r\n\033]133;P;k=c\ad\r\n"
        "\033]133;B\ae\r\n\033]133;C\af\r\ng\r\n\033]133;D\a\033]133;A\ah";
    for (size_t i=0;i<sizeof prompts-1;++i)
        check(termole_vt_feed(vt,prompts+i,1)==TERMOLE_CORE_OK,"fragmented OSC 133");
    const int directions[]={1,-1,-1,-1,1,1,1};
    for (int i=0;i<7;++i) {
        const termole_frame *visible=NULL;
        char top[8]={0};
        check(termole_vt_scroll_prompt(vt,directions[i])==TERMOLE_CORE_OK,"prompt action");
        if (termole_vt_frame(vt,&visible)==TERMOLE_CORE_OK && visible && visible->cells)
            cell_text(visible,0,0,top,sizeof top);
        check(top[0]=="ecaacee"[i],"prompt boundary");
    }
    const char alt_prompt[]="\033[?1049h\033]133;A\a\033[?1049l";
    termole_vt_feed(vt,alt_prompt,sizeof alt_prompt-1);
    check(termole_vt_prompt_offset(vt,0,-1)==2,"restore primary prompts");
    termole_vt_resize(vt,10,4);
    check(termole_vt_prompt_offset(vt,0,-1)==2,"reflow primary prompts");
    termole_vt_feed(vt,"\033[3J",4);
    check(termole_vt_prompt_offset(vt,0,-1)==0,"evict prompts");
    termole_vt_free(vt);

    /* Text and style. */
    vt = NULL;
    check(termole_vt_create(20, 4, &vt) == TERMOLE_CORE_OK, "create 20x4");
    const char* text = "Hi\033[1;32mX\033[0m";
    check(termole_vt_feed(vt, text, strlen(text)) == TERMOLE_CORE_OK, "feed styled text");

    const termole_frame* frame = NULL;
    check(termole_vt_frame(vt, &frame) == TERMOLE_CORE_OK, "frame");
    if (frame) {
        check(frame->columns == 20 && frame->rows == 4, "frame dimensions");
        check(frame->cells != NULL, "frame cells");
        if (frame->cells) {
            char h[8], i[8], x[8];
            cell_text(frame, 0, 0, h, sizeof(h));
            cell_text(frame, 0, 1, i, sizeof(i));
            cell_text(frame, 0, 2, x, sizeof(x));
            check(strcmp(h, "H") == 0 && strcmp(i, "i") == 0 && strcmp(x, "X") == 0,
                  "first row is HiX");
            /* v0.1.1 also concatenated every cell, including the blank tail. */
            char line[64] = {0};
            size_t used = 0;
            for (uint16_t col = 0; col < frame->columns; ++col) {
                size_t bytes = 0;
                if (termole_cell_text(&frame->cells[col], line + used, sizeof line - used,
                                      &bytes) != TERMOLE_CORE_OK) {
                    check(0, "first row cell UTF-8");
                    break;
                }
                used += bytes;
            }
            check(used == 3 && !strcmp(line, "HiX"), "complete styled row has no extra bytes");
            termole_cell via_cell;
            char via_text[8];
            size_t via_len = 0;
            check(termole_vt_cell(vt, 0, 0, &via_cell) == TERMOLE_CORE_OK,
                  "cell query active row");
            check(termole_cell_text(&via_cell, via_text, sizeof(via_text), &via_len) ==
                      TERMOLE_CORE_OK,
                  "cell text active row");
            check(strcmp(via_text, "H") == 0, "active cell 0,0 is H");
            check(termole_vt_cell(vt, 0, 3, &via_cell) == TERMOLE_CORE_OK &&
                      !via_cell.continuation && via_cell.codepoint_count == 0,
                  "blank columns are not wide-cell continuations");
            check((frame->cells[2].attributes & TERMOLE_CELL_BOLD) != 0, "X is bold");
            check(frame->cells[2].foreground_is_default == 0, "X has an explicit foreground");
            check(frame->cells[0].foreground_is_default == 1, "H uses the default foreground");
        }
    }

    /* Wide cells: 中 occupies two columns; the tail is a continuation. */
    termole_vt_free(vt);
    vt = NULL;
    check(termole_vt_create(10, 2, &vt) == TERMOLE_CORE_OK, "create 10x2 for wide");
    const char* wide = "\344\270\255"; /* U+4E2D */
    check(termole_vt_feed(vt, wide, strlen(wide)) == TERMOLE_CORE_OK, "feed wide char");
    check(termole_vt_frame(vt, &frame) == TERMOLE_CORE_OK, "frame after wide");
    if (frame) {
        check(frame->columns == 10 && frame->rows == 2, "resized frame dimensions");
        check(frame->cells[0].codepoint_count == 1 &&
                  frame->cells[0].codepoints[0] == 0x4E2D,
              "wide cell codepoint");
        check(frame->cells[0].width == 2, "wide cell width is 2");
        check(frame->cells[1].continuation == 1, "second cell is a continuation");
        termole_cell tail;
        check(termole_vt_cell(vt, 0, 1, &tail) == TERMOLE_CORE_OK && tail.continuation,
              "cell query identifies the wide-cell tail");
    }


    /* Modes, title and selection. */
    termole_vt_free(vt);
    vt = NULL;
    check(termole_vt_create(20, 4, &vt) == TERMOLE_CORE_OK, "create for modes");
    const char* modes_seq = "\033[?1000h\033[?1006h\033[?2004h";
    check(termole_vt_feed(vt, modes_seq, strlen(modes_seq)) == TERMOLE_CORE_OK, "feed modes");
    termole_modes modes;
    check(termole_vt_modes(vt, &modes) == TERMOLE_CORE_OK, "query modes");
    check(modes.mouse_tracking == 1, "mouse tracking enabled");
    check(modes.mouse_sgr == 1, "SGR mouse enabled");
    check(modes.bracketed_paste == 1, "bracketed paste enabled");

    const struct {
        const char* sequence;
        int alternate;
        const char* expected;
    } screens[] = {
        { "\033[?47h", 1, "47 enters the alternate screen" },
        { "\033[?47l", 0, "47 restores the primary screen" },
        { "\033[?1047h", 1, "1047 enters the alternate screen" },
        { "\033[?1047l", 0, "1047 restores the primary screen" },
        { "\033[?1049h", 1, "1049 enters the alternate screen" },
        { "\033[?1049l", 0, "1049 restores the primary screen" },
    };
    for (size_t i = 0; i < sizeof(screens) / sizeof(screens[0]); ++i) {
        check(termole_vt_feed(vt, screens[i].sequence, strlen(screens[i].sequence)) == TERMOLE_CORE_OK &&
                  termole_vt_modes(vt, &modes) == TERMOLE_CORE_OK &&
                  modes.alternate_screen == screens[i].alternate,
              screens[i].expected);
    }

    const char* title_seq = "\033]0;Hello\007";
    check(termole_vt_feed(vt, title_seq, strlen(title_seq)) == TERMOLE_CORE_OK, "feed title");
    char title[32];
    size_t title_len = 0;
    check(termole_vt_title(vt, title, sizeof(title), &title_len) == TERMOLE_CORE_OK, "title");
    check(strcmp(title, "Hello") == 0, "title text");

    const char* hello = "hello";
    check(termole_vt_feed(vt, hello, strlen(hello)) == TERMOLE_CORE_OK, "feed hello");
    check(termole_vt_select(vt, 0, 0, 0, 4) == TERMOLE_CORE_OK, "select hello");
    check(termole_vt_frame(vt, &frame) == TERMOLE_CORE_OK, "frame after select");
    if (frame) {
        int all_selected = 1;
        for (int i = 0; i < 5; ++i) all_selected &= frame->cells[i].selected;
        check(all_selected == 1, "selected cells 0..4");
        check(frame->cells[5].selected == 0, "cell 5 is not selected");
    }

    /* Callbacks: DSR response goes to write_pty; BEL and title are reported. */
    callback_state cb = { { 0 }, 0, 0, 0 };
    termole_vt_callbacks callbacks = { &cb, on_write_pty, on_bell, on_title };
    check(termole_vt_set_callbacks(vt, &callbacks) == TERMOLE_CORE_OK, "set callbacks");
    const char* dsr = "\033[6n";
    check(termole_vt_feed(vt, dsr, strlen(dsr)) == TERMOLE_CORE_OK, "feed DSR");
    check(cb.length > 0 && memchr(cb.buffer, 'R', cb.length) != NULL,
          "DSR response written back through write_pty");
    check(termole_vt_feed(vt, "\a", 1) == TERMOLE_CORE_OK, "feed bell");
    check(cb.bells == 1, "bell callback");
    check(termole_vt_feed(vt, "\033]0;Callback\007", 14) == TERMOLE_CORE_OK, "feed callback title");
    check(cb.titles >= 1, "title changed callback");
    check(termole_vt_scroll(vt, -1) == TERMOLE_CORE_OK, "scroll up by one line");
    check(termole_vt_frame(vt, &frame) == TERMOLE_CORE_OK, "frame after scroll");
    char text_buffer[512];
    size_t text_len = 0;
    check(termole_vt_text(vt, text_buffer, sizeof(text_buffer), &text_len) == TERMOLE_CORE_OK,
          "plain text");
    check(strstr(text_buffer, "hello") != NULL, "plain text contains hello");


    /* DEC 737769 must survive every possible split, even inside the mode number. */
    const char *ime_stream = "\033[?737769$p\033[?737769s\033[?1034;737769l\033[?737769$p";
    const char *ime_reply = "\033[?737769;1$y\033[?737769;2$y";
    for (size_t split = 0; split <= strlen(ime_stream); ++split) {
        cb.length = 0;
        termole_vt_feed(vt, ime_stream, split);
        termole_vt_feed(vt, ime_stream + split, strlen(ime_stream) - split);
        check(cb.length == strlen(ime_reply) && !memcmp(cb.buffer, ime_reply, cb.length),
              "IME mode query before and after disabling");
        check(termole_vt_modes(vt, &modes) == TERMOLE_CORE_OK && modes.ime_disabled,
              "IME disabled by multi-mode sequence");
        cb.length = 0;
        const char *restore = "\033[?737769;1034r\033[?737769$p";
        termole_vt_feed(vt, restore, strlen(restore));
        check(!termole_vt_modes(vt, &modes) && !modes.ime_disabled &&
              cb.length == strlen(ime_reply)/2 && !memcmp(cb.buffer, ime_reply, cb.length),
              "restore saved IME mode");
        const char *invalid = "\033[?7377690l\033[?99999999999999999999l\033[?737769:0l";
        termole_vt_feed(vt, invalid, strlen(invalid));
        check(!termole_vt_modes(vt, &modes) && !modes.ime_disabled, "ignore malformed IME modes");
        const char *disable = "\033[?737769l";
        termole_vt_feed(vt, disable, strlen(disable));
        check(!termole_vt_modes(vt, &modes) && modes.ime_disabled, "disable IME");
        cb.length = 0;
        const char *reset = "\033c\033[?737769$p";
        termole_vt_feed(vt, reset, strlen(reset));
        check(!termole_vt_modes(vt, &modes) && !modes.ime_disabled &&
              cb.length == strlen(ime_reply)/2 && !memcmp(cb.buffer, ime_reply, cb.length),
              "RIS restores IME");
    }

    /* Focus reports must not scroll a reader back to live output. */
    termole_vt *focus = NULL;
    check(termole_vt_create(10,2,&focus) == TERMOLE_CORE_OK, "focus VT");
    cb.length = 0;
    termole_vt_set_callbacks(focus, &callbacks);
    termole_vt_focus(focus, 1);
    check(!cb.length, "no unsolicited focus report");
    const char *enable = "old\r\nnew\r\nlast\033[?1004h";
    termole_vt_feed(focus, enable, strlen(enable));
    check(cb.length == 3 && !memcmp(cb.buffer,"\033[I",3), "initial focus");
    termole_vt_scroll(focus, -1);
    termole_vt_focus(focus, 0);
    termole_vt_focus(focus, 1);
    termole_vt_frame(focus, &frame);
    for (int i = 0; i < 20; ++i) {
        unsigned expected = "old       new       "[i];
        unsigned cp = frame->cells[i].codepoint_count ? frame->cells[i].codepoints[0] : ' ';
        check(cp == expected, "focus preserves visible history");
    }
    termole_vt_feed(focus,"\033[?1004l",8);
    termole_vt_focus(focus, 0);
    check(cb.length == 9 && !memcmp(cb.buffer,"\033[I\033[O\033[I",9), "disable focus reports");
    cb.length = 0;
    const char *restore = "\033[?1004;2004h\033[?1004s\033[?1004l\033[?1004r";
    for (; *restore; ++restore) termole_vt_feed(focus,restore,1);
    termole_vt_focus(focus, 1);
    const char *restart = "\033c\033[?1004h\033[?1004h\033[?1004$p";
    termole_vt_feed(focus,restart,strlen(restart));
    const char *reports = "\033[O\033[O\033[I\033[I\033[I\033[?1004;1$y";
    check(cb.length == strlen(reports) && !memcmp(cb.buffer,reports,cb.length), "focus restore, RIS and query");
    const char *mute = "\033[?1004;1042;2004l";
    cb.bells = 0;
    cb.length = 0;
    for (size_t i = 0; i <= strlen(mute); ++i) {
        termole_vt_feed(focus, "\033[?1042h", 8);
        termole_vt_feed(focus, mute, i);
        termole_vt_feed(focus, mute + i, strlen(mute) - i);
        termole_vt_feed(focus, "\a", 1);
        check(!cb.bells && !cb.length, "combined DEC 1042 reset at every split");
    }
    const char *ring = "\033[?1042s\033[?1042h\a\033[?1042r\a\033]777;notify;title;body\a"
                       "\033[?1042$p\033[?1042h\033[?1042$p\033[?1042l"
                       "\033[?10420h\033[1042h\033[?1042:1h\a";
    for (; *ring; ++ring) termole_vt_feed(focus, ring, 1);
    const char *bell_reports = "\033[?1042;2$y\033[?1042;1$y";
    check(cb.bells == 1 && cb.length == strlen(bell_reports) &&
          !memcmp(cb.buffer,bell_reports,cb.length), "BEL gates and status follow stream order");
    termole_vt_feed(focus, "\033c\a", 3);
    check(cb.bells == 2, "RIS unmutes BEL");
    termole_shell_batch alerts;
    termole_vt_take_shell_events(focus,&alerts);
    alert_bytes(focus,"\033[?1042l\a\033]777;notify;title;body\a");
    termole_vt_take_shell_events(focus,&alerts);
    check(!alerts.ring && alerts.notification_count==1 && !strcmp(alerts.notifications[0].body,"body"),
          "muting BEL leaves notifications intact");
    alert_bytes(focus,"\033[?1042h");
    const char *actions[] = {"h", "l", "l\033[?1042s\033[?1042h\033[?1042r",
                             "h\033[?1042s\033[?1042l\033[?1042r"};
    for (int i = 0; i < 4; ++i) {
        char stream[96], expected[32];
        termole_vt_feed(focus, "\033c", 2);
        termole_vt_focus(focus, i < 2);
        cb.bells = 0;
        cb.length = 0;
        int enabled = i == 0 || i == 3;
        snprintf(stream,sizeof stream,"\033[?1004h\033[?1042%s\033[?1042$p\a",actions[i]);
        snprintf(expected,sizeof expected,"\033[%c\033[?1042;%d$y",i < 2 ? 'I' : 'O',enabled ? 1 : 2);
        termole_vt_feed(focus, stream, strlen(stream));
        check(cb.bells == enabled && cb.length == strlen(expected) &&
              !memcmp(expected,cb.buffer,cb.length), "initial focus before bell status");
    }
    termole_vt_free(focus);

    /* Full-screen cell access and scrollback row count. */
    termole_vt_free(vt);
    vt = NULL;
    check(termole_vt_create(10, 2, &vt) == TERMOLE_CORE_OK, "create for history");
    const char* lines = "one\r\ntwo\r\nthree";
    check(termole_vt_feed(vt, lines, strlen(lines)) == TERMOLE_CORE_OK, "feed history lines");
    uint32_t history_rows = 0;
    check(termole_vt_history_rows(vt, &history_rows) == TERMOLE_CORE_OK, "history rows query");
    check(history_rows >= 1, "scrollback has at least one row");
    termole_cell first;
    check(termole_vt_cell(vt, 0, 0, &first) == TERMOLE_CORE_OK, "cell at screen row 0");
    char first_text[8];
    size_t first_len = 0;
    check(termole_cell_text(&first, first_text, sizeof(first_text), &first_len) == TERMOLE_CORE_OK,
          "cell text");
    check(strcmp(first_text, "o") == 0, "oldest scrollback row starts with o");
    check(termole_vt_resize(vt, 40, 2) == TERMOLE_CORE_OK, "widen terminal");
    check(termole_vt_cell(vt, 0, 39, &first) == TERMOLE_CORE_OK &&
          first.codepoint_count == 0, "short history row is padded after resize");
    termole_vt_free(vt);

    check(termole_vt_create(8, 2, &vt) == TERMOLE_CORE_OK, "palette test screen");
    const char ansi[] = "\033[34mA\033[38;2;0;55;218mB\033[48;5;12mC\033[38;5;255mD";
    check(termole_vt_feed(vt, ansi, sizeof ansi - 1) == TERMOLE_CORE_OK, "indexed and true color");
    check(termole_vt_frame(vt, &frame) == TERMOLE_CORE_OK && frame->cells[0].foreground_slot == 5 &&
          frame->cells[1].foreground_slot == 0 && frame->cells[2].background_slot == 13 &&
          frame->cells[3].foreground_slot == 256 && frame->cells[3].foreground == 0xeeeeee,
          "only palette colors follow theme changes");
    termole_vt_free(vt);
    check(termole_vt_create(20, 3, &vt) == TERMOLE_CORE_OK, "emoji screen");
    const char *clusters[] = { "©︎", "©️", "👩🏽‍💻", "!" };
    const int positions[] = {0, 1, 3, 5}, widths[] = {1, 2, 2, 1};
    for (int i = 0; i < 4; ++i)
        for (const char *p = clusters[i]; *p; ++p)
            check(!termole_vt_feed(vt, p, 1), "emoji byte");
    check(!termole_vt_frame(vt, &frame) && frame->cursor_column == 6, "emoji cursor");
    for (int i = 0; i < 4; ++i) {
        char cluster[40];
        cell_text(frame, 0, positions[i], cluster, sizeof cluster);
        check(!strcmp(cluster, clusters[i]) && frame->cells[positions[i]].width == widths[i],
              "fragmented selectors, skin tone and ZWJ");
    }
    termole_vt_set_width(vt, (termole_width_policy){.disable_shaping = 1});
    const char *join = "\033c👩‍💻!";
    termole_vt_feed(vt, join, strlen(join));
    check(!termole_vt_frame(vt, &frame) && frame->cursor_column == 5, "configured shaping after RIS");
    termole_vt_set_width(vt, (termole_width_policy){0});
    termole_vt_feed(vt, join, strlen(join));
    check(!termole_vt_frame(vt, &frame) && frame->cursor_column == 3, "restore shaping");
    termole_vt_free(vt);
    if (failures != 0) {
        fprintf(stderr, "%d VT adapter check(s) failed\n", failures);
        return 1;
    }
    puts("PASS: VT adapter contract");
    return 0;
}
