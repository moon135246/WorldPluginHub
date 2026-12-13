// Temporary in-game test client. Only registers while its marker is present.
#include "../sdk/WorldPluginHub.h"
#include <filesystem>
extern "C" WphResult WINAPI ExampleTryRegister(HINSTANCE);
extern "C" WphResult WINAPI ExampleStop();
extern "C" WphResult WINAPI ControlsStart(HINSTANCE);
extern "C" WphResult WINAPI ControlsStop();
extern "C" WphResult WINAPI WebStart(HINSTANCE);
extern "C" WphResult WINAPI WebStop();
namespace {
DWORD WINAPI verify(void* arg) {
    auto self=(HINSTANCE)arg;
    wchar_t path[32768]{};
    if(!GetModuleFileNameW(self,path,32768)) return 1;
    auto marker=std::filesystem::path(path).parent_path()/L"WorldPluginHub.Test.active";
    std::error_code ec;
    while(std::filesystem::exists(marker,ec)) {
        auto result=ExampleTryRegister(self);
        if(result==WPH_OK) result=ControlsStart(self);
        if(result==WPH_OK) result=WebStart(self);
        if(result!=WPH_OK && result!=WPH_NOT_READY && result!=WPH_BUSY) return 2;
        Sleep(250);
    }
    for(auto fn:{WebStop,ControlsStop,ExampleStop}) {
        WphResult status;
        do {status=fn();if(status==WPH_BUSY) Sleep(40);} while(status==WPH_BUSY);
        if(status!=WPH_OK) return 3;
    }
    return 0;
}
}
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,void*) {
    if(reason==DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        auto w=CreateThread(nullptr,0,verify,module,0,nullptr);
        if(w) CloseHandle(w);
    }
    return TRUE;
}
