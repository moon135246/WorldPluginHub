#include "web_assets.h"
#include "web_bridge.h"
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
    const wchar_t* error{};
    HRESULT code{};
    std::deque<Message> inbox;
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2_22> browser;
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
void fail(const wchar_t* message,HRESULT code=E_FAIL) {
    if(auto p=current();p && !p->error) {
        p->error=message;p->code=code;signal();
    }
}
constexpr auto runtimeError=L"无法启动 WebView2。请安装或修复 Microsoft Edge WebView2 Runtime，再重新打开。";
constexpr auto setupError=L"无法创建安全的网页环境。请更新 WebView2 Runtime 后重试。";
constexpr auto browserError=L"网页进程已停止。请重新打开此页。";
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
                    fail(L"缺少页面需要的脚本或样式，请检查插件的静态文件。",HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND));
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
    if(!p.messages) return;
    String source,json;
    if(FAILED(args->get_Source(&source.p)) || !source.p || !document(p,source.p) ||
       FAILED(args->get_WebMessageAsJson(&json.p)) || !json.p) return;
    // A page must explicitly opt in after persisting its state. Process
    // revocations even when the ordinary plugin message queue is full.
    if(!wcscmp(json.p,L"\"wph-life:keep\"")) {p.canUnload=false;return;}
    if(!wcscmp(json.p,L"\"wph-life:reload\"")) {p.canUnload=true;return;}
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
       !uri.p || !document(p,uri.p)) fail(L"无法载入本地网页，请检查 index.html 与资源文件。");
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

#define TRY_WEB(call) do {HRESULT result_=(call); if(FAILED(result_)) return result_;} while(false)
HRESULT configure(Page& p) {
    ComPtr<ICoreWebView2> core;
    ComPtr<ICoreWebView2Controller4> ctl;
    ComPtr<ICoreWebView2Settings> base;
    ComPtr<ICoreWebView2Settings4> settings;
    TRY_WEB(p.controller->get_CoreWebView2(&core));
    TRY_WEB(core.As(&p.browser));
    TRY_WEB(p.controller.As(&ctl));
    TRY_WEB(ctl->put_AllowExternalDrop(FALSE));
    TRY_WEB(ctl->put_IsVisible(FALSE));
    TRY_WEB(ctl->put_Bounds(bounds));
    TRY_WEB(core->get_Settings(&base));
    TRY_WEB(base.As(&settings));
    TRY_WEB(settings->put_AreHostObjectsAllowed(FALSE));
    TRY_WEB(settings->put_IsWebMessageEnabled(p.messages));
    TRY_WEB(settings->put_AreDefaultScriptDialogsEnabled(FALSE));
    TRY_WEB(settings->put_AreDefaultContextMenusEnabled(FALSE));
    TRY_WEB(settings->put_AreDevToolsEnabled(FALSE));
    TRY_WEB(settings->put_AreBrowserAcceleratorKeysEnabled(FALSE));
    TRY_WEB(settings->put_IsPasswordAutosaveEnabled(FALSE));
    TRY_WEB(settings->put_IsGeneralAutofillEnabled(FALSE));
    TRY_WEB(settings->put_IsStatusBarEnabled(FALSE));
    TRY_WEB(settings->put_IsBuiltInErrorPageEnabled(FALSE));
    auto b=p.browser.Get();
    TRY_WEB(b->AddWebResourceRequestedFilterWithRequestSourceKinds(L"*",COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL,
        COREWEBVIEW2_WEB_RESOURCE_REQUEST_SOURCE_KINDS_ALL));
    TRY_WEB(b->add_WebResourceRequested(listen<ICoreWebView2WebResourceRequestedEventHandler>(p,
        [](Page& item,auto* a){auto hr=respond(item,a);if(FAILED(hr)) fail(setupError,hr);}).Get(),&p.resource));
    TRY_WEB(b->add_NavigationStarting(listen<ICoreWebView2NavigationStartingEventHandler>(p,
        [](Page& item,auto* a){
            String uri;
            if(item.started || FAILED(a->get_Uri(&uri.p)) || !uri.p || item.url!=uri.p) {a->put_Cancel(TRUE);return;}
            item.started=true;a->get_NavigationId(&item.navigation);
        }).Get(),&p.navigate));
    TRY_WEB(b->add_FrameNavigationStarting(listen<ICoreWebView2NavigationStartingEventHandler>(p,
        [](Page&,auto* a){a->put_Cancel(TRUE);}).Get(),&p.frame));
    TRY_WEB(b->add_NewWindowRequested(listen<ICoreWebView2NewWindowRequestedEventHandler>(p,
        [](Page&,auto* a){a->put_Handled(TRUE);}).Get(),&p.popup));
    TRY_WEB(b->add_DownloadStarting(listen<ICoreWebView2DownloadStartingEventHandler>(p,
        [](Page&,auto* a){a->put_Cancel(TRUE);a->put_Handled(TRUE);}).Get(),&p.download));
    TRY_WEB(b->add_PermissionRequested(listen<ICoreWebView2PermissionRequestedEventHandler>(p,
        [](Page&,auto* a){a->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);}).Get(),&p.permission));
    TRY_WEB(b->add_LaunchingExternalUriScheme(listen<ICoreWebView2LaunchingExternalUriSchemeEventHandler>(p,
        [](Page&,auto* a){a->put_Cancel(TRUE);}).Get(),&p.scheme));
    TRY_WEB(b->add_ProcessFailed(listen<ICoreWebView2ProcessFailedEventHandler>(p,
        [](Page&,auto*){state->reset=true;fail(browserError);}).Get(),&p.failed));
    TRY_WEB(b->add_NavigationCompleted(listen<ICoreWebView2NavigationCompletedEventHandler>(p,completed).Get(),&p.complete));
    if(p.messages) TRY_WEB(b->add_WebMessageReceived(
        listen<ICoreWebView2WebMessageReceivedEventHandler>(p,receive).Get(),&p.message));
    TRY_WEB(ctl->add_AcceleratorKeyPressed(listen<ICoreWebView2AcceleratorKeyPressedEventHandler>(p,keyboard).Get(),&p.key));
    TRY_WEB(ctl->add_MoveFocusRequested(listen<ICoreWebView2MoveFocusRequestedEventHandler>(p,
        [](Page&,auto* a){a->put_Handled(TRUE);PostMessageW(panel,WM_NEXTDLGCTL,(WPARAM)GetDlgItem(panel,111),TRUE);}).Get(),&p.focus));
    p.configured=true;
    return b->Navigate(p.url.c_str());
}
#undef TRY_WEB

void createEnvironment() {
    String local;
    if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&local.p))) {fail(runtimeError);return;}
    auto data=fs::path(local.p)/L"WorldPluginHub"/L"WebView2";
    state->initializing=true;
    auto hr=CreateCoreWebView2EnvironmentWithOptions(nullptr,data.c_str(),nullptr,
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
        [](HRESULT result,ICoreWebView2Environment* env)->HRESULT {
            CallbackScope guard;
            if(!state) return S_OK;
            state->initializing=false;
            if(FAILED(result) || !env) fail(runtimeError,result);
            else {state->environment=env;signal();}
            return S_OK;
        }).Get());
    if(FAILED(hr)) {state->initializing=false;fail(runtimeError,hr);}
}
void createController(Page& p) {
    state->creating=true;
    auto hr=state->environment->CreateCoreWebView2Controller(panel,
        Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
        [g=p.generation](HRESULT result,ICoreWebView2Controller* controller)->HRESULT {
            CallbackScope guard;
            if(!state) return S_OK;
            state->creating=false;
            auto item=current();
            if(!item || item->generation!=g || item->error) state->obsolete=controller;
            else if(FAILED(result) || !controller) {state->reset=true;fail(browserError,result);}
            else item->controller=controller;
            signal();return S_OK;
        }).Get());
    if(FAILED(hr)) {state->creating=false;state->reset=true;fail(browserError,hr);}
}
// Window messages can arrive twice for the same transition. Only the STA
// pump changes the memory policy, outside of WebView event callbacks.
void adjustMemory(Page& p) {
    if(showing) {
        if(p.lowMemory) {
            p.browser->put_MemoryUsageTargetLevel(COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_NORMAL);
            p.lowMemory=false;
        }
        if(p.rest==Rest::suspended) {
            auto hr=p.browser->Resume();
            if(FAILED(hr)) {fail(browserError,hr);return;}
        }
        // A late TrySuspend completion is reconciled on the next pump.
        if(p.rest!=Rest::pending) p.rest=Rest::awake;
        return;
    }
    if(!p.lowMemory) {
        p.browser->put_MemoryUsageTargetLevel(COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_LOW);
        p.lowMemory=true;
    }
    if(p.rest!=Rest::awake || !p.hiddenSince || GetTickCount64()-p.hiddenSince<suspendDelayMs) return;
    p.rest=Rest::pending;
    auto hr=p.browser->TrySuspend(Callback<ICoreWebView2TrySuspendCompletedHandler>(
        [g=p.generation](HRESULT result,BOOL suspended)->HRESULT {
            CallbackScope guard;
            if(auto item=current();item && item->generation==g) {
                item->rest=SUCCEEDED(result) && suspended?Rest::suspended:Rest::declined;
                signal();
            }
            return S_OK;
        }).Get());
    if(FAILED(hr)) p.rest=Rest::declined;
}
void advance(Page& p) {
    if(p.error) return;
    if(!p.loaded && GetTickCount64()>p.deadline) {fail(L"网页启动超时，请检查 WebView2 Runtime 并重试。");return;}
    if(!p.assets->done) return;
    if(p.assets->error) {fail(p.assets->error);return;}
    if(!state->environment) {
        if(!state->initializing) createEnvironment();
        return;
    }
    if(!p.controller) {
        if(!state->creating) createController(p);
        return;
    }
    if(!p.configured) {
        auto hr=configure(p);
        if(FAILED(hr)) fail(setupError,hr);
        return;
    }
    if(!p.loaded) return;
    if(!p.shown) {
        p.shown=true;
        if(p.messages) outbox.bind(p.handle,p.generation);
        webStatus(true,nullptr);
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
        catch(...) {fail(L"插件处理网页消息失败，请查看插件日志。");return;}
    }
    if(!p.inbox.empty()) signal();
    // Do not wake sleeping JS with a late worker response. The bounded
    // outbox is drained on resume and invalidated by close().
    if(p.rest==Rest::pending || p.rest==Rest::suspended) return;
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
        wchar_t detail[120]{};
        swprintf_s(detail,L"Web #%llu generation %llu, HRESULT 0x%08lX: ",p->handle,p->generation,ULONG(p->code));
        close();
        webStatus(false,error);
        try {log(std::wstring(detail)+error);} catch(...) {}
    }
}
void close() {
    if(!state || !state->page) return;
    outbox.bind();
    auto p=std::move(state->page);
    if(p->assets) p->assets->cancelled=true;
    if(auto b=p->browser.Get()) {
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
        p->controller->remove_AcceleratorKeyPressed(p->key);
        p->controller->remove_MoveFocusRequested(p->focus);
        p->controller->Close();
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
    } catch(...) {close();webStatus(false,setupError);}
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
