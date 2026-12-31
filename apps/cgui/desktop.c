#include "desktop.h"
#include "host.h"
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Optional system sd-bus ABI. No desktop daemon or development package is
// required to run the terminal. All callbacks run on the X11 event thread.
typedef struct sd_bus bus;
typedef struct sd_bus_message message;
typedef struct sd_bus_slot slot;
typedef struct sd_bus_error bus_error;
typedef int (*handler)(message *,void *,bus_error *);
static struct {
    void *library;
    int (*open_user)(bus **);
    bus *(*flush_close_unref)(bus *);
    int (*match_signal_async)(bus *,slot **,const char *,const char *,const char *,const char *,handler,handler,void *);
    int (*process)(bus *,message **);
    int (*message_new_method_call)(bus *,message **,const char *,const char *,const char *,const char *);
    int (*message_append)(message *,const char *,...);
    int (*message_open_container)(message *,char,const char *);
    int (*message_close_container)(message *);
    int (*message_read)(message *,const char *,...);
    int (*message_set_expect_reply)(message *,int);
    const char *(*message_get_sender)(message *);
    const char *(*message_get_member)(message *);
    message *(*message_unref)(message *);
    int (*send)(bus *,message *,uint64_t *);
    int (*call_async)(bus *,slot **,message *,handler,void *,uint64_t);
} api;

#define SERVICE "org.freedesktop.Notifications"
#define OBJECT "/org/freedesktop/Notifications"

static bool load_bus(void)
{
    if (api.library) return true;
    api.library=dlopen("libsystemd.so.0",RTLD_NOW|RTLD_LOCAL);
    if (!api.library) return false;
#define LOAD(name) if (!(api.name=dlsym(api.library,"sd_bus_" #name))) goto fail
    LOAD(open_user);
    LOAD(flush_close_unref);
    LOAD(match_signal_async);
    LOAD(process);
    LOAD(message_new_method_call);
    LOAD(message_append);
    LOAD(message_open_container);
    LOAD(message_close_container);
    LOAD(message_read);
    LOAD(message_set_expect_reply);
    LOAD(message_get_sender);
    LOAD(message_get_member);
    LOAD(message_unref);
    LOAD(send);
    LOAD(call_async);
#undef LOAD
    return true;
fail:
    dlclose(api.library);
    api.library=NULL;
    return false;
}

static void close_id(desktop_state *s,const char *owner,uint32_t id)
{
    message *m=NULL;
    if (api.message_new_method_call(s->bus,&m,owner,OBJECT,SERVICE,"CloseNotification")<0) return;
    if (api.message_append(m,"u",id)>=0 && api.message_set_expect_reply(m,0)>=0)
        api.send(s->bus,m,NULL);
    api.message_unref(m);
}

static void finish(desktop_state *s,bool close_remote,bool report,bool clicked)
{
    s->queued=false;
    notice_file_clear(&s->file);
    if (s->pending) s->cancelled=true;
    if (s->helper.active) notice_stop(&s->helper,s->children,s->config,close_remote);
    else if (!s->id) return;
    else if (close_remote) close_id(s,s->owner,s->id);
    s->id=0;
    s->deadline=0;
    posix_active_notification(s->view,NULL);
    if (report) {
        char bytes[320];
        size_t n=termole_notification_response(&s->notice,clicked,s->notice.button,bytes);
        if (n) posix_send(s->view,bytes,n);
    }
}

void desktop_clear(desktop_state *s,bool report)
{
    finish(s,true,report,false);
}

static void activate(desktop_state *s);

static int event(message *m,void *userdata,bus_error *error)
{
    (void)error;
    desktop_state *s=userdata;
    const char *sender=api.message_get_sender(m);
    uint32_t id;
    if (!s->id || !sender || strcmp(sender,s->owner) ||
        api.message_read(m,"u",&id)<=0 || id!=s->id) return 0;
    const char *action=NULL;
    if (!strcmp(api.message_get_member(m),"NotificationClosed")) {
        uint32_t reason;
        if (api.message_read(m,"u",&reason)>0) finish(s,false,true,false);
        return 0;
    }
    if (api.message_read(m,"s",&action)<=0) return 0;
    if (strcmp(action,"default")) {
        if (strlen(action)!=1 || action[0]<'1' || action[0]>'0'+s->notice.button_count) return 0;
        s->notice.button=(uint8_t)(action[0]-'0');
    }
    activate(s);
    return 0;
}

static void activate(desktop_state *s)
{
    finish(s,true,true,true);
    if (s->scripted && s->host) script_notification_click(s->host,&s->notice,s->cols,s->rows);
    if (s->notice.focus) {
        XEvent request={0};
        request.xclient.type=ClientMessage;
        request.xclient.window=s->window;
        request.xclient.message_type=XInternAtom(s->display,"_NET_ACTIVE_WINDOW",False);
        request.xclient.format=32;
        request.xclient.data.l[0]=1;
        XSendEvent(s->display,DefaultRootWindow(s->display),False,
                   SubstructureRedirectMask|SubstructureNotifyMask,&request);
        XFlush(s->display);
    }
}

static int owner_changed(message *m,void *userdata,bus_error *error)
{
    (void)error;
    desktop_state *s=userdata;
    const char *name,*previous,*current;
    if (s->id && api.message_read(m,"sss",&name,&previous,&current)>0 &&
        !strcmp(name,SERVICE) && !strcmp(previous,s->owner) && strcmp(previous,current))
        finish(s,false,true,false);
    return 0;
}

static bool connect_bus(desktop_state *s)
{
    if (s->bus) return true;
    const char *address=getenv("DBUS_SESSION_BUS_ADDRESS");
    if ((address && !*address) || !load_bus() || api.open_user(&s->bus)<0) return false;
    if (api.match_signal_async(s->bus,NULL,"org.freedesktop.DBus","/org/freedesktop/DBus",
                               "org.freedesktop.DBus","NameOwnerChanged",owner_changed,NULL,s)<0 ||
        api.match_signal_async(s->bus,NULL,SERVICE,OBJECT,SERVICE,"ActionInvoked",event,NULL,s)<0 ||
        api.match_signal_async(s->bus,NULL,SERVICE,OBJECT,SERVICE,"NotificationClosed",event,NULL,s)<0) {
        s->bus=api.flush_close_unref(s->bus);
        return false;
    }
    return true;
}

static int accepted(message *m,void *userdata,bus_error *error)
{
    (void)error;
    desktop_state *s=userdata;
    s->pending=false;
    const char *owner=api.message_get_sender(m);
    uint32_t id;
    if (!owner || strlen(owner)>=sizeof s->owner || api.message_read(m,"u",&id)<=0 || !id) {
        if (!s->cancelled) notice_file_clear(&s->file);
        return 0;
    }
    if (s->cancelled) {
        close_id(s,owner,id);
        return 0;
    }
    strcpy(s->owner,owner);
    s->id=id;
    int timeout=s->notice.timeout_ms;
    s->deadline=timeout ? s->now+(timeout<0 ? 30000 : timeout) : 0;
    posix_active_notification(s->view,&s->notice);
    return 0;
}

static const char *sound_name(const char *name)
{
    if (!strcmp(name,"error")) return "dialog-error";
    if (!strcmp(name,"warn") || !strcmp(name,"warning")) return "dialog-warning";
    if (!strcmp(name,"info")) return "dialog-information";
    if (!strcmp(name,"question")) return "dialog-question";
    return name;
}

static void submit(desktop_state *s)
{
    s->queued=false;
    if (*s->config->notice_command) {
        if (!notice_start(&s->helper,s->config,&s->notice,s->title,s->file.name,s->replace)) {
            notice_file_clear(&s->file);
            return;
        }
        int timeout=s->notice.timeout_ms;
        s->deadline=timeout ? s->now+(timeout<0 ? 30000 : timeout) : 0;
        posix_active_notification(s->view,&s->notice);
        return;
    }
    if (!connect_bus(s)) { notice_file_clear(&s->file); return; }
    const termole_notification *n=&s->notice;
    message *m=NULL;
    if (api.message_new_method_call(s->bus,&m,SERVICE,OBJECT,SERVICE,"Notify")<0) { notice_file_clear(&s->file); return; }
    // Escape markup interpreted by notification daemons.
    char body[sizeof n->body*5+1];
    size_t used=0;
    for (const char *p=n->body;*p;++p) {
        const char *escape=*p=='&' ? "&amp;" : *p=='<' ? "&lt;" : *p=='>' ? "&gt;" : NULL;
        if (escape) { size_t len=strlen(escape); memcpy(body+used,escape,len); used+=len; }
        else body[used++]=*p;
    }
    body[used]=0;
    if (api.message_append(m,"susss",*n->app_name?n->app_name:"Termen",0u,*s->file.name?s->file.name:"utilities-terminal",
                           *n->title?n->title:"Termen",body)<0 ||
        api.message_open_container(m,'a',"s")<0 || api.message_append(m,"ss","default","Open")<0) goto done;
    for (unsigned i=0;i<n->button_count;++i) {
        char key[]={(char)('1'+i),0};
        if (api.message_append(m,"ss",key,n->labels+n->label_offsets[i])<0) goto done;
    }
    if (api.message_close_container(m)<0 || api.message_open_container(m,'a',"{sv}")<0 ||
        api.message_append(m,"{sv}","urgency","y",(int)n->urgency)<0) goto done;
    if (*n->category && api.message_append(m,"{sv}","category","s",n->category)<0) goto done;
    if (!*n->sound_name || !strcmp(n->sound_name,"silent")) {
        if (api.message_append(m,"{sv}","suppress-sound","b",1)<0) goto done;
    } else if (strcmp(n->sound_name,"system") &&
               api.message_append(m,"{sv}","sound-name","s",sound_name(n->sound_name))<0) goto done;
    if (api.message_close_container(m)<0 || api.message_append(m,"i",n->timeout_ms)<0) goto done;
    s->cancelled=false;
    s->pending=api.call_async(s->bus,NULL,m,accepted,s,3000000)>=0;
done:
    if (!s->pending) notice_file_clear(&s->file);
    api.message_unref(m);
}

static void queue_notice(desktop_state *s,const termole_shell_batch *batch,int index)
{
    bool same=s->helper.active && *s->notice.id && !strcmp(s->notice.id,batch->notifications[index].id);
    s->replace=same ? s->helper.reply.id : 0;
    finish(s,!same,true,false);
    notice_icon *image=posix_notice_icon(s->view,index);
    notice_file_set(&s->file,image);
    free(image);
    s->notice=batch->notifications[index];
    s->scripted=script_owns_notification(batch,index);
    s->queued=true;
}

void desktop_update(void *data,const termole_shell_batch *batch,int selected)
{
    desktop_state *s=data;
    for (unsigned i=0;i<=batch->request_count;++i) {
        if (batch->reset_before[i]) desktop_clear(s,false);
        if (i==batch->request_count) break;
        const termole_notice_request *r=&batch->requests[i];
        if (r->action==TERMOLE_NOTICE_SHOW && r->offset==selected) {
            queue_notice(s,batch,selected);
            selected=-1;
        } else if (r->action==TERMOLE_NOTICE_CLOSE && strlen(s->notice.id)==r->length &&
                   !memcmp(s->notice.id,batch->control_ids+r->offset,r->length)) desktop_clear(s,false);
    }
    if (selected>=0) queue_notice(s,batch,selected);
}

void desktop_poll(desktop_state *s,const startup_config *cfg,bool focused,bool visible)
{
    if ((s->queued || s->pending || s->id || s->helper.active) && (cfg->disable_notifications ||
        (s->deadline && s->now>=s->deadline) ||
        !termole_notification_allowed(&s->notice,!cfg->allow_focused_notifications,focused,visible)))
        desktop_clear(s,true);
    if (s->queued && !s->pending) submit(s);
    if (s->helper.active) {
        int action=notice_poll(&s->helper,s->notice.button_count);
        if (action==-2) desktop_clear(s,true);
        if (action>=0) {
            s->notice.button=(uint8_t)action;
            activate(s);
        }
    }
    for (unsigned i=0;s->bus && i<32;++i) {
        int rc=api.process(s->bus,NULL);
        if (!rc) break;
        if (rc<0) {
            finish(s,false,false,false);
            s->pending=false;
            s->bus=api.flush_close_unref(s->bus);
            break;
        }
    }
}

void desktop_close(desktop_state *s)
{
    desktop_clear(s,false);
    if (s->bus) s->bus=api.flush_close_unref(s->bus);
    if (api.library) {
        dlclose(api.library);
        api.library=NULL;
    }
}
