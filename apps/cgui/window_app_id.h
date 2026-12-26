#pragma once
#include <stdbool.h>
#include <windows.h>
#include <shellapi.h>
#include <propsys.h>

/* PKEY_AppUserModel_ID. Keep the property on the individual HWND. */
static const PROPERTYKEY window_app_id_key = {
    {0x9f4c2855,0x9f79,0x4b39,{0xa8,0xd0,0xe1,0xd4,0x2d,0xe1,0xd5,0xf3}},5
};

static inline bool set_window_app_id(HWND window, const char *id)
{
    wchar_t text[129];
    PROPVARIANT value={0};
    if (*id) {
        if (!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,id,-1,text,129)) return false;
        value.vt=VT_LPWSTR;
        value.pwszVal=text;
    }
    IPropertyStore *store=NULL;
    if (FAILED(SHGetPropertyStoreForWindow(window,&IID_IPropertyStore,(void **)&store))) return false;
    HRESULT result=store->lpVtbl->SetValue(store,&window_app_id_key,&value);
    store->lpVtbl->Release(store);
    if (SUCCEEDED(result)) {
        if (*id) SetPropW(window,L"Termole.AppId",(HANDLE)1);
        else RemovePropW(window,L"Termole.AppId");
    }
    return SUCCEEDED(result);
}
