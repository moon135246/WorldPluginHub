#include "hub.h"
#include <mutex>
#include <memory>

namespace hub {
std::map<WphHandle, Plugin> plugins;
bool inCallback=false;
namespace {
std::atomic<HWND> endpoint{};
struct Request {
    Plugin plugin;
    bool binding{};
    WphHandle handle{};
    WphResult result{WPH_NOT_READY};
    std::atomic<bool> done{};
};
std::mutex pendingLock;
std::map<UINT_PTR,std::shared_ptr<Request>> pending;
UINT_PTR nextTicket{};
WphHandle nextHandle{};

WphResult submit(const std::shared_ptr<Request>& request) {
    HWND window=endpoint.load();
    if(!window) return WPH_NOT_READY;
    UINT_PTR ticket;
    {
        std::lock_guard lock(pendingLock);
        ticket=++nextTicket;
        pending.emplace(ticket,request);
    }
    // A window procedure may spin a nested loop or reply early. The UI owns
    // a copy and must finish the transaction before the client can unload.
    SendMessageW(window,dispatchMessage,ticket,0);
    {
        std::lock_guard lock(pendingLock);
        if(pending.erase(ticket)) return WPH_NOT_READY;
    }
    request->done.wait(false);
    return request->result;
}
bool valid(const char* id,const wchar_t* name,const wchar_t* version) {
    size_t n=strnlen_s(id,97);
    if(!n || n>96 || !name || !*name || wcsnlen_s(name,129)>128 || wcsnlen_s(version,49)>48) return false;
    for(size_t i=0;i<n;++i) {
        char c=id[i];
        if(!((c>='a' && c<='z') || (c>='0' && c<='9') || c=='.' || c=='_' || c=='-')) return false;
    }
    return true;
}
WphResult registerEntry(Plugin plugin,WphHandle* out) {
    auto r=std::make_shared<Request>();
    r->plugin=std::move(plugin);
    auto result=submit(r);
    if(result==WPH_OK) *out=r->handle;
    return result;
}
WphResult WINAPI add(const WphPluginV1* p,WphHandle* out) {
    if(!out) return WPH_INVALID;
    *out=0;
    if(!p || p->size<sizeof(*p) || !valid(p->id,p->name,p->version) ||
        wcsnlen_s(p->description,257)>256 || (!!p->create_page==!!p->open_window)) return WPH_INVALID;
    try {
        return registerEntry({p->id,p->name,p->version?p->version:L"",p->description?p->description:L"",
            p->context,p->create_page,p->open_window,{},nullptr},out);
    } catch(...) {return WPH_ERROR;}
}
WphResult WINAPI addWeb(const WphWebPageV1* p,WphHandle* out) {
    if(!out) return WPH_INVALID;
    *out=0;
    if(!p || p->size<sizeof(*p) || p->abi!=WPH_WEB_ABI_V1 || !valid(p->id,p->name,p->version) ||
       p->permissions!=(p->on_message?WPH_WEB_MESSAGES:0u) || !p->root ||
       wcsnlen_s(p->root,2049)>2048) return WPH_INVALID;
    try {
        std::wstring root=p->root;
        std::replace(root.begin(),root.end(),L'/',L'\\');
        if(root.size()<4 || !iswalpha(root[0]) || root[1]!=L':' || root[2]!=L'\\' ||
           root.find_first_of(L":*?\"<>|",2)!=std::wstring::npos || root.find(L"\\..\\")!=std::wstring::npos ||
           root.ends_with(L"\\..")) return WPH_INVALID;
        return registerEntry({p->id,p->name,p->version?p->version:L"",{},p->context,
            nullptr,nullptr,std::move(root),p->on_message},out);
    } catch(...) {return WPH_ERROR;}
}
WphResult WINAPI remove(WphHandle handle) {
    if(!handle) return WPH_INVALID;
    try {
        auto r=std::make_shared<Request>();
        r->handle=handle;
        return submit(r);
    } catch(...) {return WPH_ERROR;}
}
uint32_t WINAPI getLanguage() {
    return endpoint.load()?language.load():uint32_t(WPH_LANG_NONE);
}
WphResult WINAPI bindLanguage(WphHandle handle,const WphLocalizationV1* p) {
    if(!handle) return WPH_INVALID;
    if(p && (p->size<sizeof(*p) || p->abi!=WPH_LANGUAGE_ABI_V1 ||
       wcsnlen_s(p->name_zh,129)>128 || wcsnlen_s(p->name_en,129)>128 ||
       wcsnlen_s(p->description_zh,257)>256 || wcsnlen_s(p->description_en,257)>256)) return WPH_INVALID;
    try {
        auto r=std::make_shared<Request>();
        r->handle=handle;
        r->binding=true;
        if(p) r->plugin.locale={p->name_zh?p->name_zh:L"",p->name_en?p->name_en:L"",
            p->description_zh?p->description_zh:L"",p->description_en?p->description_en:L"",p->on_change};
        return submit(r);
    } catch(...) {return WPH_ERROR;}
}
WphResult apply(Request& r) {
    if(inCallback) return WPH_BUSY;
    CallbackScope scope;
    if(r.binding) {
        auto it=plugins.find(r.handle);
        if(it==plugins.end()) return WPH_NOT_FOUND;
        auto& plugin=it->second;
        std::swap(plugin.locale,r.plugin.locale);
        try {prepareIndex(0);}
        catch(...) {std::swap(plugin.locale,r.plugin.locale);throw;}
        changed(0);
        notifyLanguage(r.handle,plugin);
    } else if(!r.handle) {
        for(const auto& [key,entry]:plugins)
            if(entry.id==r.plugin.id) return WPH_DUPLICATE_ID;
        r.handle=++nextHandle;
        plugins.emplace(r.handle,std::move(r.plugin));
        try {prepareIndex(0);}
        catch(...) {plugins.erase(r.handle);throw;}
        changed(0);
    } else {
        if(!plugins.contains(r.handle)) return WPH_NOT_FOUND;
        prepareIndex(r.handle);
        plugins.erase(r.handle);
        changed(r.handle);
    }
    return WPH_OK;
}
}
void publishEndpoint(HWND window) {endpoint.store(window);}
void dispatch(UINT_PTR ticket) {
    std::shared_ptr<Request> request;
    {
        std::lock_guard lock(pendingLock);
        auto it=pending.find(ticket);
        if(it==pending.end()) return;
        request=std::move(it->second);
        pending.erase(it);
    }
    try {request->result=apply(*request);}
    catch(...) {request->result=WPH_ERROR;}
    request->done.store(true);
    request->done.notify_all();
}
}

extern "C" __declspec(dllexport) const WphApiV1 *WINAPI WorldPluginHub_GetApi(uint32_t abi) {
    static const WphApiV1 api{sizeof(WphApiV1),WPH_ABI_V1,hub::add,hub::remove};
    return abi==WPH_ABI_V1 ? &api : nullptr;
}
extern "C" __declspec(dllexport) const WphWebApiV1 *WINAPI WorldPluginHub_GetWebApi(uint32_t abi) {
    static const WphWebApiV1 api{sizeof(WphWebApiV1),WPH_WEB_ABI_V1,hub::addWeb,hub::remove,hub::web::post};
    return abi==WPH_WEB_ABI_V1 ? &api : nullptr;
}

extern "C" __declspec(dllexport) const WphLanguageApiV1 *WINAPI WorldPluginHub_GetLanguageApi(uint32_t abi) {
    static const WphLanguageApiV1 api{sizeof(api),WPH_LANGUAGE_ABI_V1,hub::getLanguage,hub::bindLanguage};
    return abi==WPH_LANGUAGE_ABI_V1 ? &api : nullptr;
}
