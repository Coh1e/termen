#include "plugins.h"
#include "script/plugin.h"
#include "gui/cview_layout.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

void plugins_menu(void *context,HWND owner,POINT point,const char *text,size_t length)
{
    selection_plugins *plugins=context;
    HMENU menu=CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu,MF_STRING,1,L"Copy");
    for (unsigned i=0;i<plugins->count;++i) {
        wchar_t label[257],escaped[513];
        if (!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,termole_plugin_label(plugins->items[i]),
                                 -1,label,257)) continue;
        unsigned j=0;
        for (unsigned k=0;label[k];++k) {
            if (label[k]==L'&') escaped[j++]=L'&';
            escaped[j++]=label[k];
        }
        escaped[j]=0;
        AppendMenuW(menu,MF_STRING,i+2,escaped);
    }
    if (point.x==-1 && point.y==-1) {
        point=(POINT){0};
        ClientToScreen(owner,&point);
    }
    UINT id=(plugins->track ? plugins->track : TrackPopupMenu)(menu,
        TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,point.x,point.y,0,owner,NULL);
    DestroyMenu(menu);
    if (!IsWindow(owner) || !id || id>plugins->count+1) return;
    char *result=NULL,*error=NULL;
    if (id!=1) {
        if (termole_plugin_invoke(plugins->items[id-2],text,length,&result,&error)!=TERMOLE_STATUS_OK)
            fprintf(stderr,"termole: %s\n",error ? error : "plugin command failed");
        text=result;
        length=result ? strlen(result) : 0;
    }
    if (text && !cview_write_clipboard(owner,text,length))
        fprintf(stderr,"termole: clipboard write failed\n");
    termole_free(error);
    termole_free(result);
}
