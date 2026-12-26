#pragma once
#include "../sdk/WorldPluginHubWeb.h"
#include "../sdk/WorldPluginHubLanguage.h"
#include <algorithm>
#include <atomic>
#include <map>
#include <string>
#include <vector>

namespace hub {
inline std::atomic<uint32_t> language{WPH_LANG_ZH};
inline bool english() {return language.load()==WPH_LANG_EN;}
inline const wchar_t* tr(const wchar_t* zh,const wchar_t* en) {return english()?en:zh;}

struct Localization {
    std::wstring zh,en,descZh,descEn;
    WphLanguageChanged callback{};
};
struct Plugin {
    std::string id;
    std::wstring name, version, description;
    void *context{};
    WphCreatePage create{};
    WphOpenWindow open{};
    std::wstring root;
    WphWebMessage message{};
    Localization locale{};
    const std::wstring& title(bool en=english()) const {
        auto& text=en?locale.en:locale.zh;
        return text.empty()?name:text;
    }
    const std::wstring& details() const {
        auto& text=english()?locale.descEn:locale.descZh;
        return text.empty()?description:text;
    }
};

extern HINSTANCE instance;
extern HWND game, panel;
extern std::map<WphHandle, Plugin> plugins;
extern bool inCallback;
constexpr UINT dispatchMessage = WM_APP + 60;
void publishEndpoint(HWND window);
void dispatch(UINT_PTR ticket);
struct CallbackScope {
    bool before=inCallback;
    CallbackScope(){inCallback=true;}
    ~CallbackScope(){inCallback=before;}
};
void prepareIndex(WphHandle omit);
void changed(WphHandle removed) noexcept;
void notifyLanguage(WphHandle handle,const Plugin& p) noexcept;
struct WebFailure {
    const wchar_t* message;
    const wchar_t* translation;
    bool missingSecurityInterface;
    constexpr WebFailure(const wchar_t* text=nullptr,const wchar_t* en=nullptr,bool missing=false):
        message(text),translation(en),missingSecurityInterface(missing) {}
    const wchar_t* text() const {return translation?tr(message,translation):message;}
    explicit operator bool() const {return message!=nullptr;}
};
void webStatus(WebFailure failure={});
bool toggleKey(int vk);
namespace web {
constexpr UINT wake=WM_APP+61, dismiss=WM_APP+62;
void mount(WphHandle handle,const std::wstring& root,bool messages);
void close();
void pump();
bool tick(bool releaseHidden,bool forget);
bool matches(uint64_t g);
void size(RECT rect);
void visible(bool show);
void moved();
void release();
WphResult WINAPI post(WphHandle,uint64_t,const char*,const char*);
}
void log(const std::wstring& message);
DWORD WINAPI run(void*);
}
