#pragma once
#include "../sdk/WorldPluginHubWeb.h"
#include <algorithm>
#include <atomic>
#include <map>
#include <string>
#include <vector>

namespace hub {
struct Plugin {
    std::string id;
    std::wstring name, version, description;
    void *context{};
    WphCreatePage create{};
    WphOpenWindow open{};
    std::wstring root;
    WphWebMessage message{};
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
struct WebFailure {
    const wchar_t* message;
    bool missingSecurityInterface;
    constexpr WebFailure(const wchar_t* text=nullptr,bool missing=false):
        message(text),missingSecurityInterface(missing) {}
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
