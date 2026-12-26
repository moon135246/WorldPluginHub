#include "WorldPluginHubControls.h"

#include "WorldPluginHubLanguage.h"

namespace {
wph::Field options[]={
    {wph::Kind::Toggle,L"启用通知"},
    {wph::Kind::Slider,L"停留时间（秒）",5,1,15},
    {wph::Kind::Action,L"发送测试通知"}
};
void WINAPI translate(WphHandle,uint32_t lang,HWND page,void*) {
    const bool en=lang==WPH_LANG_EN;
    options[0].name=en?L"Show notifications":L"启用通知";
    options[1].name=en?L"Duration (seconds)":L"停留时间（秒）";
    options[2].name=en?L"Send test notification":L"发送测试通知";
    if(page) {
        for(int i=0;i<3;++i) SetDlgItemTextW(page,i+1,options[i].name);
        RedrawWindow(page,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
    }
}
void changed(unsigned index,int value,void*) {
    // Post work to the plugin's own queue here. Never wait for the game thread.
    if(index==2) {
        OutputDebugStringW(options[0].value?L"Notification enabled\n":L"Notification disabled\n");
        MessageBeep(MB_OK);
    }
    (void)value;
}
wph::Form form{nullptr,L"WorldPluginHub.Example.Controls.v1",options,3,changed};
WphHandle token{};
}

extern "C" WphResult WINAPI ControlsStart(HINSTANCE module) {
    if(token) return WPH_OK;
    const auto* api=WphFindApiV1();
    if(!api) return WPH_NOT_READY;
    form.module=module;
    WphPluginV1 entry{};
    entry.size=sizeof(entry);
    entry.id="example.controls";
    entry.name=L"通知设置";
    entry.version=L"1.0";
    entry.context=&form;
    entry.create_page=wph::createForm;
    auto result=api->register_plugin(&entry,&token);
    if(result==WPH_OK) {
        if(auto language=WphFindLanguageApiV1()) {
            WphLocalizationV1 labels{sizeof(labels),WPH_LANGUAGE_ABI_V1};
            labels.name_en=L"Notifications";
            labels.on_change=translate;
            language->bind(token,&labels);
        }
    }
    return result;
}

extern "C" WphResult WINAPI ControlsStop() {
    if(!token) return WPH_OK;
    auto api=WphFindApiV1();
    if(!api) return WPH_NOT_READY;
    auto result=api->unregister_plugin(token);
    if(result==WPH_OK) {
        token=0;
        UnregisterClassW(form.windowClass,form.module);
    }
    return result;
}
