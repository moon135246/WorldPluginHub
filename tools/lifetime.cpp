#include <windows.h>
// Change only this DLL's DPI input to the header. Exercise a real HWND,
// vertical scroll bar, mouse drag and WM_DPICHANGED_AFTERPARENT handling.
static UINT dpi=144;
static UINT testDpi(HWND){return dpi;}
#define GetDpiForWindow testDpi
#include "../sdk/WorldPluginHubControls.h"
#undef GetDpiForWindow
#include <atomic>
namespace {
WphHandle handle{};
wph::Field fields[1024];
std::atomic<int> result{-1};
void nested(unsigned,int,void*) {
    auto thread=CreateThread(nullptr,0,[](void*)->DWORD{
        result=WphFindApiV1()->unregister_plugin(handle);
        return 0;
    },nullptr,0,nullptr);
    auto end=GetTickCount64()+3000;
    while(result<0 && GetTickCount64()<end) {
        MSG msg{};
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&msg);
        Sleep(1);
    }
    CloseHandle(thread);
}
wph::Form form{nullptr,L"Wph.Lifetime",fields,1024,nested};
}
extern "C" __declspec(dllexport) WphResult WINAPI Start(HINSTANCE module) {
    for(auto& item:fields) item={wph::Kind::Toggle,L"滚动测试"};
    form.module=module;
    WphPluginV1 e{sizeof(e),"test.lifetime",L"长表单",nullptr,nullptr,&form,wph::createForm,nullptr};
    return WphFindApiV1()->register_plugin(&e,&handle);
}
extern "C" __declspec(dllexport) int WINAPI NestedResult(){return result;}
extern "C" __declspec(dllexport) void WINAPI Scale(HWND page) {
    dpi=192;SendMessageW(page,WM_DPICHANGED_AFTERPARENT,0,0);
}
extern "C" __declspec(dllexport) WphResult WINAPI Stop() {
    auto status=WphFindApiV1()->unregister_plugin(handle);
    if(status==WPH_OK && !UnregisterClassW(form.windowClass,form.module)) return WPH_ERROR;
    return status;
}
