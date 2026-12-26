// Build as an x64 DLL or include these routines in a plugin's existing lifecycle.
#include "WorldPluginHub.h"

#include "WorldPluginHubLanguage.h"

namespace {
constexpr wchar_t pageClass[]=L"Wph.Example.Page.v1";
HINSTANCE owner{};
WphHandle handle{};
bool enabled=false;
bool english=false;
const wchar_t* caption() {return english?L"Enable example option":L"启用示例选项";}
void WINAPI translate(WphHandle,uint32_t lang,HWND page,void*) {
    english=lang==WPH_LANG_EN;
    if(page) SetDlgItemTextW(page,1,caption());
}

LRESULT CALLBACK pageProc(HWND page,UINT msg,WPARAM wp,LPARAM lp) {
    if(msg==WM_CREATE) {
        HWND check=CreateWindowW(L"BUTTON",caption(),WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_AUTOCHECKBOX,
            0,0,1,1,page,(HMENU)1,owner,nullptr);
        if(!check) return -1;
        SendMessageW(check,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),FALSE);
        SendMessageW(check,BM_SETCHECK,enabled?BST_CHECKED:BST_UNCHECKED,0);
        return 0;
    }
    if(msg==WM_SIZE) {
        int gap=MulDiv(12,GetDpiForWindow(page),96);
        MoveWindow(GetDlgItem(page,1),gap,gap,LOWORD(lp)>2*gap?LOWORD(lp)-2*gap:1,3*gap,TRUE);
        return 0;
    }
    if(msg==WM_COMMAND && LOWORD(wp)==1 && HIWORD(wp)==BN_CLICKED) {
        enabled=SendDlgItemMessageW(page,1,BM_GETCHECK,0,0)==BST_CHECKED;
        return 0;
    }
    return DefWindowProcW(page,msg,wp,lp);
}
HWND WINAPI createPage(HWND parent,void*) {
    WNDCLASSW wc{};
    wc.hInstance=owner;wc.lpfnWndProc=pageProc;wc.lpszClassName=pageClass;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);
    if(!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) return nullptr;
    return CreateWindowExW(WS_EX_CONTROLPARENT,pageClass,L"",WS_CHILD|WS_CLIPCHILDREN,
        0,0,1,1,parent,nullptr,owner,nullptr);
}
}

// Invoke both entry points from the same plugin worker, outside DllMain.
extern "C" __declspec(dllexport) WphResult WINAPI ExampleTryRegister(HINSTANCE pluginModule) {
    if(handle) return WPH_OK;
    auto api=WphFindApiV1();
    if(!api) return WPH_NOT_READY;
    owner=pluginModule;
    WphPluginV1 entry{};
    entry.size=sizeof(entry);entry.id="example.hub-page";entry.name=L"接入示例";
    entry.version=L"1.0";entry.description=L"测试插件的嵌入页面";entry.create_page=createPage;
    auto result=api->register_plugin(&entry,&handle);
    if(result==WPH_OK) {
        if(auto language=WphFindLanguageApiV1()) {
            WphLocalizationV1 labels{sizeof(labels),WPH_LANGUAGE_ABI_V1};
            labels.name_en=L"Example plugin";
            labels.on_change=translate;
            language->bind(handle,&labels);
        }
    }
    return result;
}
extern "C" __declspec(dllexport) WphResult WINAPI ExampleStop() {
    if(!handle) return WPH_OK;
    auto api=WphFindApiV1();
    if(!api) return WPH_NOT_READY;
    auto result=api->unregister_plugin(handle);
    if(result==WPH_OK) {
        handle=0;
        UnregisterClassW(pageClass,owner);
    }
    return result;
}
