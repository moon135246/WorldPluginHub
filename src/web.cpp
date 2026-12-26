#include "web_assets.h"
#include "web_bridge.h"
#include "compat.h"
#include <wrl.h>
#include <WebView2.h>
#include <shlobj.h>
#include <shlwapi.h>

namespace hub::web {
using namespace Microsoft::WRL;
namespace {
struct String {
    LPWSTR p{};
    ~String(){CoTaskMemFree(p);}
};
enum class Rest {awake, pending, suspended, declined};
constexpr ULONGLONG suspendDelayMs=1500,releaseDelayMs=10000;
struct Page {
    WphHandle handle{};
    uint64_t generation{};
    std::shared_ptr<Assets> assets;
    std::wstring origin,url;
    bool messages{},configured{},loaded{},shown{},started{};
    ULONGLONG navigation{},deadline{},hiddenSince{};
    Rest rest=Rest::awake;
    bool lowMemory{},canUnload{};
    bool languageRequested{};
    uint32_t sentLanguage{};
    WebFailure error;
    const wchar_t* stage{};
    HRESULT code{};
    std::deque<Message> inbox;
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2_22> browser;
    ComPtr<ICoreWebView2_3> suspend;
    ComPtr<ICoreWebView2_19> memory;
    EventRegistrationToken resource{},navigate{},frame{},popup{},download{},permission{},scheme{},
        failed{},complete{},message{},key{},focus{};
};
struct State {
    ComPtr<ICoreWebView2Environment> environment;
    ComPtr<ICoreWebView2Controller> obsolete;
    bool initializing{},creating{},reset{};
    std::unique_ptr<Page> page;
};
State* state{}; // released on the STA, never as part of DLL teardown
uint64_t serial{};
Outbox outbox;
RECT bounds{};
bool showing{},deferred{};
Page* current() {return state?state->page.get():nullptr;}
void signal(){PostMessageW(panel,wake,0,0);}
void fail(WebFailure error,HRESULT code=E_FAIL,const wchar_t* stage=L"page") {
    if(auto p=current();p && !p->error) {
        p->error=error;p->code=code;p->stage=stage;signal();
    }
}
void diagnostic(const wchar_t* stage,HRESULT code) noexcept {
    try {
        wchar_t value[24]{};
        swprintf_s(value,L"0x%08lX",ULONG(code));
        log(std::wstring(L"WebView2 ")+stage+L", HRESULT "+value);
    } catch(...) {}
}
constexpr WebFailure missingError{L"未找到 WebView2 Runtime。请安装 Microsoft Edge WebView2 Runtime 后重试。",
    L"Microsoft Edge WebView2 Runtime was not found. Install it and try again."};
constexpr WebFailure environmentError{L"无法创建 WebView2 环境。请检查缓存目录权限或修复 Runtime 后重试。",
    L"Could not start WebView2. Check cache permissions or repair the runtime and retry."};
constexpr WebFailure controllerError{L"无法创建 WebView2 页面控制器。请重试或修复 Runtime。",
    L"Could not create the WebView2 controller. Try again or repair the runtime."};
constexpr WebFailure interfaceError{
    L"当前运行时缺少必要的安全接口，已阻止此网页加载。\n"
    L"请单独更新 Microsoft Edge WebView2 Runtime，无需升级 Windows 或 Edge 浏览器。\n"
    L"退出游戏后，从微软官网下载并运行 Evergreen 独立安装程序（x64），再启动游戏。",
    L"Safety features are missing. The page was blocked.\n"
    L"Update WebView2 Runtime only. Windows and Edge need no update.\n"
    L"Exit the game, run Microsoft’s Evergreen Standalone Installer (x64), then restart the game.",true};
constexpr WebFailure setupError{L"无法启用网页安全保护，已阻止加载。请重试。若仍失败，请查看 runtime.log 中的错误信息。",
    L"This page was blocked because its security settings could not be applied. Retry or check runtime.log."};
constexpr WebFailure browserError{L"网页进程已停止。请重新打开此页。",
    L"The browser process stopped. Reopen this page."};
bool unavailable(HRESULT hr) {
    return hr==HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
}
void environmentFailure(HRESULT hr,const wchar_t* stage) {
    fail(unavailable(hr)?missingError:environmentError,hr,stage);
}
bool document(const Page& p,std::wstring_view uri) {
    return uri.starts_with(p.url) && (uri.size()==p.url.size() || uri[p.url.size()]==L'#');
}

HRESULT respond(Page& p,ICoreWebView2WebResourceRequestedEventArgs* args) {
    ComPtr<ICoreWebView2WebResourceRequest> req;
    String url,method;
    const Resource* asset=nullptr;
    if(SUCCEEDED(args->get_Request(&req)) && SUCCEEDED(req->get_Uri(&url.p)) && url.p &&
       SUCCEEDED(req->get_Method(&method.p)) && method.p && !wcscmp(method.p,L"GET")) {
        std::wstring_view uri=url.p;
        if(uri.starts_with(p.origin)) {
            auto path=uri.substr(p.origin.size());
            auto it=p.assets->files.find(std::wstring(path.substr(0,path.find_first_of(L"?#"))));
            if(it!=p.assets->files.end()) asset=&it->second;
            else if(!p.loaded) {
                COREWEBVIEW2_WEB_RESOURCE_CONTEXT type{};
                args->get_ResourceContext(&type);
                if(type==COREWEBVIEW2_WEB_RESOURCE_CONTEXT_SCRIPT || type==COREWEBVIEW2_WEB_RESOURCE_CONTEXT_STYLESHEET)
                    fail({L"缺少页面需要的脚本或样式，请检查插件的静态文件。",L"Required script or stylesheet missing. Check the plugin files."},HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND));
            }
        }
    }
    ComPtr<IStream> content;
    std::wstring headers=L"Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
        L"Referrer-Policy: no-referrer\r\nCross-Origin-Resource-Policy: same-origin\r\n"
        L"Content-Security-Policy: default-src 'none'; script-src 'self'; style-src 'self' 'unsafe-inline'; "
        L"img-src 'self' data:; font-src 'self'; connect-src 'self'; frame-src 'none'; frame-ancestors 'none'; "
        L"worker-src 'none'; object-src 'none'; base-uri 'none'; form-action 'none'\r\nContent-Type: ";
    if(asset) {
        headers+=asset->mime;
        content.Attach(SHCreateMemStream(asset->bytes.data(),UINT(asset->bytes.size())));
        if(!content) return E_OUTOFMEMORY;
    } else headers+=L"text/plain";
    ComPtr<ICoreWebView2WebResourceResponse> response;
    auto hr=state->environment->CreateWebResourceResponse(content.Get(),asset?200:403,
        asset?L"OK":L"Forbidden",headers.c_str(),&response);
    return FAILED(hr)?hr:args->put_Response(response.Get());
}

template<class Interface,class Fn> auto listen(const Page& page,Fn handler) {
    return Callback<Interface>([g=page.generation,handler](auto*,auto* args)->HRESULT {
        CallbackScope guard;
        if(auto p=current();p && p->generation==g) {
            try {handler(*p,args);}
            catch(...) {fail(setupError);}
        }
        return S_OK;
    });
}
void receive(Page& p,ICoreWebView2WebMessageReceivedEventArgs* args) {
    if(!p.messages || !p.configured || !p.started || p.error) return;
    String source,json;
    if(FAILED(args->get_Source(&source.p)) || !source.p || !document(p,source.p) ||
       FAILED(args->get_WebMessageAsJson(&json.p)) || !json.p) return;
    // A page must explicitly opt in after persisting its state. Process
    // revocations even when the ordinary plugin message queue is full.
    if(!wcscmp(json.p,L"\"wph-life:keep\"")) {p.canUnload=false;return;}
    if(!wcscmp(json.p,L"\"wph-life:reload\"")) {p.canUnload=true;return;}
    if(!wcscmp(json.p,L"\"wph-lang:listen\"")) {
        if(!p.languageRequested) {p.languageRequested=true;signal();}
        return;
    }
    if(p.inbox.size()>=64) return;
    Message m;
    if(parse(json.p,m)) {
        p.inbox.push_back(std::move(m));
        if(p.inbox.size()==1) signal();
    }
}
void completed(Page& p,ICoreWebView2NavigationCompletedEventArgs* args) {
    UINT64 id{};
    if(FAILED(args->get_NavigationId(&id)) || p.navigation!=id) return;
    BOOL success{};
    String uri;
    if(FAILED(args->get_IsSuccess(&success)) || !success || FAILED(p.browser->get_Source(&uri.p)) ||
       !uri.p || !document(p,uri.p)) fail({L"无法载入本地网页，请检查 index.html 与资源文件。",L"Page load failed. Check index.html and local files."});
    else {p.loaded=true;signal();}
}
void keyboard(Page& p,ICoreWebView2AcceleratorKeyPressedEventArgs* args) {
    UINT key{};
    COREWEBVIEW2_KEY_EVENT_KIND kind{};
    args->get_VirtualKey(&key);args->get_KeyEventKind(&kind);
    if(key==VK_ESCAPE || toggleKey(int(key))) {
        args->put_Handled(TRUE);
        COREWEBVIEW2_PHYSICAL_KEY_STATUS status{};
        args->get_PhysicalKeyStatus(&status);
        if(kind==COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN && !status.WasKeyDown)
            PostMessageW(panel,dismiss,WPARAM(p.generation),key);
    }
}

// No mode permits navigation with weaker request coverage. A partially
// configured controller is closed before presenting Retry.
bool checkSetup(const wchar_t* step,HRESULT hr,WebFailure error=setupError) {
    if(hr==S_OK) return true;
    state->reset=true;
    fail(error,hr,step);
    return false;
}
// Only an explicit QueryInterface failure for a required security capability
// warrants the update instructions. A failed setter is not a version check.
bool requireSecurityInterface(const wchar_t* name,auto& source,auto& target) {
    auto hr=compat::missing(name)?E_NOINTERFACE:source.As(&target);
    return checkSetup(name,hr,hr==E_NOINTERFACE?interfaceError:setupError);
}
#define REQUIRE_WEB(step,call) do { \
    if(!checkSetup(step,compat::missing(step)?E_ACCESSDENIED:(call))) return; \
} while(false)
void configure(Page& p) {
    ComPtr<ICoreWebView2> core;
    ComPtr<ICoreWebView2Controller4> ctl;
    ComPtr<ICoreWebView2Settings> base;
    ComPtr<ICoreWebView2Settings4> settings;
    REQUIRE_WEB(L"ICoreWebView2Controller.get_CoreWebView2",p.controller->get_CoreWebView2(&core));
    REQUIRE_WEB(L"ICoreWebView2.get_Settings",core->get_Settings(&base));
    REQUIRE_WEB(L"ICoreWebView2Settings.put_IsWebMessageEnabled(false)",base->put_IsWebMessageEnabled(FALSE));
    if(!requireSecurityInterface(L"ICoreWebView2_22",core,p.browser)) return;
    if(!requireSecurityInterface(L"ICoreWebView2Controller4",p.controller,ctl)) return;
    REQUIRE_WEB(L"ICoreWebView2Controller4.put_AllowExternalDrop",ctl->put_AllowExternalDrop(FALSE));
    REQUIRE_WEB(L"ICoreWebView2Controller4.put_IsVisible",ctl->put_IsVisible(FALSE));
    REQUIRE_WEB(L"ICoreWebView2Controller4.put_Bounds",ctl->put_Bounds(bounds));
    if(!requireSecurityInterface(L"ICoreWebView2Settings4",base,settings)) return;
    REQUIRE_WEB(L"ICoreWebView2Settings4.put_AreHostObjectsAllowed",settings->put_AreHostObjectsAllowed(FALSE));
    REQUIRE_WEB(L"ICoreWebView2Settings4.put_AreDefaultScriptDialogsEnabled",settings->put_AreDefaultScriptDialogsEnabled(FALSE));
    REQUIRE_WEB(L"ICoreWebView2Settings4.put_AreDefaultContextMenusEnabled",settings->put_AreDefaultContextMenusEnabled(FALSE));
    REQUIRE_WEB(L"ICoreWebView2Settings4.put_AreDevToolsEnabled",settings->put_AreDevToolsEnabled(FALSE));
    REQUIRE_WEB(L"ICoreWebView2Settings4.put_AreBrowserAcceleratorKeysEnabled",settings->put_AreBrowserAcceleratorKeysEnabled(FALSE));
    REQUIRE_WEB(L"ICoreWebView2Settings4.put_IsPasswordAutosaveEnabled",settings->put_IsPasswordAutosaveEnabled(FALSE));
    REQUIRE_WEB(L"ICoreWebView2Settings4.put_IsGeneralAutofillEnabled",settings->put_IsGeneralAutofillEnabled(FALSE));
    REQUIRE_WEB(L"ICoreWebView2Settings4.put_IsStatusBarEnabled",settings->put_IsStatusBarEnabled(FALSE));
    REQUIRE_WEB(L"ICoreWebView2Settings4.put_IsBuiltInErrorPageEnabled",settings->put_IsBuiltInErrorPageEnabled(FALSE));
    auto b=p.browser.Get();
    REQUIRE_WEB(L"ICoreWebView2_22.AddWebResourceRequestedFilterWithRequestSourceKinds",b->AddWebResourceRequestedFilterWithRequestSourceKinds(L"*",COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL,
        COREWEBVIEW2_WEB_RESOURCE_REQUEST_SOURCE_KINDS_ALL));
    REQUIRE_WEB(L"ICoreWebView2_22.add_WebResourceRequested",b->add_WebResourceRequested(listen<ICoreWebView2WebResourceRequestedEventHandler>(p,
        [](Page& item,auto* a){
            auto hr=respond(item,a);
            if(FAILED(hr)) fail(setupError,hr,L"ICoreWebView2.WebResourceRequested");
        }).Get(),&p.resource));
    REQUIRE_WEB(L"ICoreWebView2_22.add_NavigationStarting",b->add_NavigationStarting(listen<ICoreWebView2NavigationStartingEventHandler>(p,
        [](Page& item,auto* a){
            String uri;
            if(item.started || FAILED(a->get_Uri(&uri.p)) || !uri.p || item.url!=uri.p) {a->put_Cancel(TRUE);return;}
            item.started=true;a->get_NavigationId(&item.navigation);
        }).Get(),&p.navigate));
    REQUIRE_WEB(L"ICoreWebView2_22.add_FrameNavigationStarting",b->add_FrameNavigationStarting(listen<ICoreWebView2NavigationStartingEventHandler>(p,
        [](Page&,auto* a){a->put_Cancel(TRUE);}).Get(),&p.frame));
    REQUIRE_WEB(L"ICoreWebView2_22.add_NewWindowRequested",b->add_NewWindowRequested(listen<ICoreWebView2NewWindowRequestedEventHandler>(p,
        [](Page&,auto* a){a->put_Handled(TRUE);}).Get(),&p.popup));
    REQUIRE_WEB(L"ICoreWebView2_22.add_DownloadStarting",b->add_DownloadStarting(listen<ICoreWebView2DownloadStartingEventHandler>(p,
        [](Page&,auto* a){a->put_Cancel(TRUE);a->put_Handled(TRUE);}).Get(),&p.download));
    REQUIRE_WEB(L"ICoreWebView2_22.add_PermissionRequested",b->add_PermissionRequested(listen<ICoreWebView2PermissionRequestedEventHandler>(p,
        [](Page&,auto* a){a->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);}).Get(),&p.permission));
    REQUIRE_WEB(L"ICoreWebView2_22.add_LaunchingExternalUriScheme",b->add_LaunchingExternalUriScheme(listen<ICoreWebView2LaunchingExternalUriSchemeEventHandler>(p,
        [](Page&,auto* a){a->put_Cancel(TRUE);}).Get(),&p.scheme));
    REQUIRE_WEB(L"ICoreWebView2_22.add_ProcessFailed",b->add_ProcessFailed(listen<ICoreWebView2ProcessFailedEventHandler>(p,
        [](Page&,auto*){state->reset=true;fail(browserError);}).Get(),&p.failed));
    REQUIRE_WEB(L"ICoreWebView2_22.add_NavigationCompleted",b->add_NavigationCompleted(listen<ICoreWebView2NavigationCompletedEventHandler>(p,completed).Get(),&p.complete));
    REQUIRE_WEB(L"ICoreWebView2Controller4.add_AcceleratorKeyPressed",ctl->add_AcceleratorKeyPressed(listen<ICoreWebView2AcceleratorKeyPressedEventHandler>(p,keyboard).Get(),&p.key));
    REQUIRE_WEB(L"ICoreWebView2Controller4.add_MoveFocusRequested",ctl->add_MoveFocusRequested(listen<ICoreWebView2MoveFocusRequestedEventHandler>(p,
        [](Page&,auto* a){a->put_Handled(TRUE);PostMessageW(panel,WM_NEXTDLGCTL,(WPARAM)GetDlgItem(panel,111),TRUE);}).Get(),&p.focus));
    // Optional optimizations never replace a required interface. Prefer
    // TrySuspend, which already changes the memory target on success.
    auto suspend=compat::missing(L"ICoreWebView2_3")?E_NOINTERFACE:core.As(&p.suspend);
    if(FAILED(suspend)) diagnostic(L"optional ICoreWebView2_3",suspend);
    auto memory=compat::missing(L"ICoreWebView2_19")?E_NOINTERFACE:core.As(&p.memory);
    if(FAILED(memory)) diagnostic(L"optional ICoreWebView2_19",memory);

    if(p.error) return;
    if(p.messages) {
        REQUIRE_WEB(L"ICoreWebView2_22.add_WebMessageReceived",b->add_WebMessageReceived(
            listen<ICoreWebView2WebMessageReceivedEventHandler>(p,receive).Get(),&p.message));
        REQUIRE_WEB(L"ICoreWebView2Settings.put_IsWebMessageEnabled(true)",settings->put_IsWebMessageEnabled(TRUE));
#ifdef WPH_COMPAT_TEST
        log(L"[test] bridge enabled");
#endif
    }
    if(p.error) return;
    p.configured=true;
#ifdef WPH_COMPAT_TEST
    log(L"[test] Navigate");
#endif
    auto hr=b->Navigate(p.url.c_str());
    if(FAILED(hr)) fail({L"无法打开本地页面，请检查插件资源后重试。",L"Could not open the local page. Check plugin files and retry."},hr,L"ICoreWebView2.Navigate");
}
#undef REQUIRE_WEB

void createEnvironment(const Page& p) {
    String local;
    auto pathResult=SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&local.p);
    if(FAILED(pathResult) || !local.p) {
        fail(environmentError,FAILED(pathResult)?pathResult:E_POINTER,L"SHGetKnownFolderPath");
        return;
    }
    auto data=fs::path(local.p)/L"WorldPluginHub"/L"WebView2";
    state->initializing=true;
    const auto hr=compat::missing(L"Runtime")?HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND):
        compat::missing(L"Environment")?E_ACCESSDENIED:
        CreateCoreWebView2EnvironmentWithOptions(nullptr,data.c_str(),nullptr,
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
        [g=p.generation](HRESULT result,ICoreWebView2Environment* env)->HRESULT {
            CallbackScope guard;
            if(!state) return S_OK;
            state->initializing=false;
            auto item=current();
            if(item && item->generation==g && !item->error) {
                if(FAILED(result) || !env) environmentFailure(FAILED(result)?result:E_POINTER,
                    L"CreateCoreWebView2EnvironmentWithOptions.completed");
                else {
                    state->environment=env;
                    String version;
                    auto status=env->get_BrowserVersionString(&version.p);
                    if(SUCCEEDED(status) && version.p) {
                        try {log(std::wstring(L"WebView2 runtime=")+version.p);} catch(...) {}
                    } else diagnostic(L"ICoreWebView2Environment.get_BrowserVersionString",status);
                }
            }
            signal();
            return S_OK;
        }).Get());
    if(FAILED(hr)) {
        state->initializing=false;
        environmentFailure(hr,L"CreateCoreWebView2EnvironmentWithOptions");
    }
}
void createController(Page& p) {
    state->creating=true;
    auto hr=compat::missing(L"Controller")?E_FAIL:state->environment->CreateCoreWebView2Controller(panel,
        Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
        [g=p.generation](HRESULT result,ICoreWebView2Controller* controller)->HRESULT {
            CallbackScope guard;
            if(!state) return S_OK;
            state->creating=false;
            auto item=current();
            if(!item || item->generation!=g || item->error) state->obsolete=controller;
            else if(FAILED(result) || !controller) {
                state->obsolete=controller;
                state->reset=true;
                fail(controllerError,FAILED(result)?result:E_POINTER,L"ICoreWebView2Environment.CreateCoreWebView2Controller.completed");
            } else item->controller=controller;
            signal();return S_OK;
        }).Get());
    if(FAILED(hr)) {
        state->creating=false;state->reset=true;
        fail(controllerError,hr,L"ICoreWebView2Environment.CreateCoreWebView2Controller");
    }
}
// Window messages can arrive twice for the same transition. Only the STA
// pump changes the memory policy, outside of WebView event callbacks.
void memoryTarget(Page& p,bool low) {
    if(!p.memory || p.lowMemory==low) return;
    auto hr=p.memory->put_MemoryUsageTargetLevel(low?COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_LOW:
        COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_NORMAL);
    if(SUCCEEDED(hr)) p.lowMemory=low;
    else {
        diagnostic(L"optional ICoreWebView2_19.put_MemoryUsageTargetLevel",hr);
        p.memory.Reset();
    }
}
void adjustMemory(Page& p) {
    if(showing) {
        memoryTarget(p,false);
        if(p.rest==Rest::suspended) {
            auto hr=p.suspend->Resume();
            if(FAILED(hr)) {fail(browserError,hr,L"ICoreWebView2_3.Resume");return;}
        }
        // A late TrySuspend completion is reconciled on the next pump.
        if(p.rest!=Rest::pending) p.rest=Rest::awake;
        return;
    }
    if(!p.suspend || p.rest==Rest::declined) {
        p.rest=Rest::declined;
        memoryTarget(p,true);
        return;
    }
    if(p.rest!=Rest::awake || !p.hiddenSince || GetTickCount64()-p.hiddenSince<suspendDelayMs) return;
    p.rest=Rest::pending;
    auto hr=p.suspend->TrySuspend(Callback<ICoreWebView2TrySuspendCompletedHandler>(
        [g=p.generation](HRESULT result,BOOL suspended)->HRESULT {
            CallbackScope guard;
            if(auto item=current();item && item->generation==g) {
                item->rest=SUCCEEDED(result) && suspended?Rest::suspended:Rest::declined;
                if(FAILED(result)) diagnostic(L"optional ICoreWebView2_3.TrySuspend.completed",result);
                signal();
            }
            return S_OK;
        }).Get());
    if(FAILED(hr)) {
        diagnostic(L"optional ICoreWebView2_3.TrySuspend",hr);
        p.rest=Rest::declined;
        memoryTarget(p,true);
    }
}
void advance(Page& p) {
    if(p.error) return;
    if(!p.loaded && GetTickCount64()>p.deadline) {
        auto stage=!p.assets->done?L"assets":!state->environment?L"environment":
            !p.controller?L"controller":L"navigation";
        fail({L"网页启动超时，请检查 WebView2 Runtime 并重试。",L"Page startup timed out. Check WebView2 Runtime and retry."},HRESULT_FROM_WIN32(ERROR_TIMEOUT),stage);
        return;
    }
    if(!p.assets->done) return;
    if(p.assets->error) {fail(p.assets->error,E_FAIL,L"assets");return;}
    if(!state->environment) {
        if(!state->initializing) createEnvironment(p);
        return;
    }
    if(!p.controller) {
        if(!state->creating) createController(p);
        return;
    }
    if(!p.configured) {
        configure(p);
        return;
    }
    if(!p.loaded) return;
    if(!p.shown) {
        p.shown=true;
        if(p.messages) outbox.bind(p.handle,p.generation);
        webStatus();
        showing=IsWindowVisible(panel)!=FALSE;
        if(!showing && !p.hiddenSince) p.hiddenSince=GetTickCount64();
        p.controller->put_IsVisible(showing);
    }
    adjustMemory(p);
    for(int i=0;i<8 && !p.inbox.empty() && !p.error;i++) {
        auto m=std::move(p.inbox.front());p.inbox.pop_front();
        auto it=plugins.find(p.handle);
        if(it==plugins.end() || !it->second.message) return;
        auto fn=it->second.message;
        void* ctx=it->second.context;
        try {fn(p.handle,p.generation,m.name.c_str(),m.value.c_str(),ctx);}
        catch(...) {fail({L"插件处理网页消息失败，请查看插件日志。",L"The plugin could not process a message. Check the plugin log."});return;}
    }
    if(!p.inbox.empty()) signal();
    // Do not wake sleeping JS with a late worker response. The bounded
    // outbox is drained on resume and invalidated by close().
    if(!showing || p.rest==Rest::pending || p.rest==Rest::suspended) return;
    // This read-only channel is opt-in and scoped to the validated document.
    // Keep only the latest language, including while suspended or loading.
    if(p.languageRequested && p.sentLanguage!=language.load()) {
        String uri;
        if(p.error || FAILED(p.browser->get_Source(&uri.p)) || !uri.p || !document(p,uri.p)) return;
        auto hr=p.browser->PostWebMessageAsString(tr(L"wph-lang:zh",L"wph-lang:en"));
        if(SUCCEEDED(hr)) p.sentLanguage=language.load();
        else diagnostic(L"language",hr);
    }
    for(auto& reply:outbox.take()) {
        String uri;
        if(p.error || FAILED(p.browser->get_Source(&uri.p)) || !uri.p || !document(p,uri.p)) break;
        auto hr=p.browser->PostWebMessageAsString(reply.c_str());
        if(FAILED(hr)) {fail(browserError,hr);break;}
    }
}
}

void pump() {
    if(!state) return;
    if(inCallback) {deferred=true;return;}
    deferred=false;
    CallbackScope guard;
    if(state->obsolete) {state->obsolete->Close();state->obsolete.Reset();}
    auto p=current();
    if(!p) return;
    try {advance(*p);}
    catch(...) {fail(setupError);}
    if(p->error) {
        auto error=p->error;
        wchar_t detail[240]{};
        swprintf_s(detail,L"Web #%llu generation %llu, %ls, HRESULT 0x%08lX: ",
            p->handle,p->generation,p->stage,ULONG(p->code));
        close();
        webStatus(error);
        try {log(std::wstring(detail)+error.message);} catch(...) {}
    }
}
void close() {
    if(!state || !state->page) return;
    outbox.bind();
    auto p=std::move(state->page);
    if(p->assets) p->assets->cancelled=true;
    if(auto b=p->browser.Get();b && p->configured) {
        b->remove_WebResourceRequested(p->resource);
        b->remove_NavigationStarting(p->navigate);
        b->remove_FrameNavigationStarting(p->frame);
        b->remove_NewWindowRequested(p->popup);
        b->remove_DownloadStarting(p->download);
        b->remove_PermissionRequested(p->permission);
        b->remove_LaunchingExternalUriScheme(p->scheme);
        b->remove_ProcessFailed(p->failed);
        b->remove_NavigationCompleted(p->complete);
        if(p->messages) b->remove_WebMessageReceived(p->message);
    }
    if(p->controller) {
        if(p->configured) {
            p->controller->remove_AcceleratorKeyPressed(p->key);
            p->controller->remove_MoveFocusRequested(p->focus);
        }
        // Close also removes handlers registered before a failed setup.
        auto hr=p->controller->Close();
        if(FAILED(hr)) diagnostic(L"ICoreWebView2Controller.Close",hr);
#ifdef WPH_COMPAT_TEST
        else log(L"[test] controller closed");
#endif
    }
    if(state->reset) {state->environment.Reset();state->reset=false;}
}
void mount(WphHandle h,const std::wstring& root,bool messages) {
    try {
        if(!state) state=new State;
        auto& p=*(state->page=std::make_unique<Page>());
        p.generation=++serial;p.handle=h;p.messages=messages;
        GUID id{};
        if(FAILED(CoCreateGuid(&id))) {fail(setupError);return;}
        wchar_t guid[40]{};
        StringFromGUID2(id,guid,40);
        CharLowerBuffW(guid,38);
        p.origin=L"https://wph-"+std::wstring(guid+1,36)+L".invalid/";
        p.url=p.origin+L"index.html";
        showing=IsWindowVisible(panel)!=FALSE;
        if(!showing) p.hiddenSince=GetTickCount64();
        p.deadline=GetTickCount64()+20000;
        p.assets=snapshot(root,panel);
    } catch(...) {close();webStatus(setupError);}
}
bool tick(bool releaseHidden,bool forget) {
    if(!state || inCallback) return false;
    auto p=current();
    if(p && !showing && p->hiddenSince) {
        auto elapsed=GetTickCount64()-p->hiddenSince;
        bool canDiscard=releaseHidden || (p->shown && p->canUnload && p->inbox.empty());
        if((forget || (canDiscard && elapsed>=releaseDelayMs)) && !IsWindowVisible(panel)) {
            CallbackScope guard;
            close();
            return true;
        }
        if(p->shown && p->rest==Rest::awake && elapsed>=suspendDelayMs) deferred=true;
    }
    if(deferred || state->obsolete || (p && (!p->shown || p->error || !p->inbox.empty()))) pump();
    return false;
}
bool matches(uint64_t g){auto p=current();return p && p->generation==g;}
void visible(bool show) {
    if(showing==show) return;
    showing=show;
    if(auto p=current()) {
        p->hiddenSince=show?0:GetTickCount64();
        if(p->shown) {
            p->controller->put_IsVisible(show);
            deferred=true;
            signal();
        }
    }
}
void size(RECT rect) {
    bounds=rect;
    if(auto p=current();p && p->controller) p->controller->put_Bounds(bounds);
}
void moved() {
    if(auto p=current();p && p->controller) p->controller->NotifyParentWindowPositionChanged();
}
void release() {
    close();
    delete state;state=nullptr;
}
WphResult WINAPI post(WphHandle h,uint64_t g,const char* name,const char* value) {
    if(!h || !g || !name || !value) return WPH_INVALID;
    try {
        std::string_view event(name,strnlen_s(name,49)),text(value,strnlen_s(value,WPH_WEB_MAX_BYTES+1));
        if(!validName(event) || !validText(text)) return WPH_INVALID;
        return outbox.send(h,g,encode(event,text));
    } catch(...) {return WPH_ERROR;}
}
}
