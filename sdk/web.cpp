// Add to your DLL. Put the web/ directory beside it. No WebView2 headers required.
#include "WorldPluginHubWeb.h"
#include <filesystem>
#include <string>

#include "WorldPluginHubLanguage.h"

namespace {
WphHandle token{};
std::string note="星链观测"; // UI-thread state survives switching pages.
void WINAPI receive(WphHandle handle,uint64_t generation,const char* event,const char* text,void*) {
    if(!strcmp(event,"save")) {
        if(!*text || strlen(text)>240 || strpbrk(text,"\r\n")) return;
        note=text;
    } else if(strcmp(event,"ready") || *text) return;
    auto api=WphFindWebApiV1();
    if(api) api->post(handle,generation,"state",note.c_str());
}
}
extern "C" WphResult WINAPI WebStart(HINSTANCE self) {
    if(token) return WPH_OK;
    auto api=WphFindWebApiV1();
    if(!api) return WPH_NOT_READY;
    wchar_t path[32768]{};
    if(!GetModuleFileNameW(self,path,32768)) return WPH_ERROR;
    auto root=std::filesystem::path(path).parent_path()/L"web";
    WphWebPageV1 p{sizeof(p),WPH_WEB_ABI_V1,"example.web",L"网页手记",L"1.0",
        root.c_str(),WPH_WEB_MESSAGES,receive,nullptr};
    auto result=api->register_page(&p,&token);
    if(result==WPH_OK) {
        if(auto language=WphFindLanguageApiV1()) {
            WphLocalizationV1 labels{sizeof(labels),WPH_LANGUAGE_ABI_V1};
            labels.name_en=L"Field notes";
            language->bind(token,&labels);
        }
    }
    return result;
}
extern "C" WphResult WINAPI WebStop() {
    if(!token) return WPH_OK;
    auto api=WphFindWebApiV1();
    if(!api) return WPH_NOT_READY;
    auto result=api->unregister_plugin(token);
    if(result==WPH_OK) token=0;
    return result;
}
