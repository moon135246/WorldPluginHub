#include "hub.h"
#include "compat.h"
#include "wph_version.h"
#include "paint.h"
#include "keys.h"
#include "overlays.h"
#include "workspace.h"
#include <commctrl.h>
#include <windowsx.h>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace fs = std::filesystem;
#include <cmath>

namespace hub {
using namespace skin;
HWND game{},panel{};
namespace {
constexpr int top=46,bottom=34;
constexpr int languageWidth=102,languageRight=50,versionRight=languageRight+languageWidth+13;
enum Control { Search=110, Library, Settings, Close, Action, Binding, ResetKeys, Catalog,
               Fold, Find, Clear, Resume, Compact, Inset, ReleaseWeb, SecondKey, RemoveKey, Startup,
               Opacity, ResetOpacity, CopyRuntimeLink, Language };
enum class View { library, settings, plugin };
Shortcuts shortcuts;
bool showHint=true;
fs::path dataDir,settingsPath;
View view=View::library;
int width=960,height=540,dpi=96,sidebar=216;
int homeX=52,homeY=46,homeWidth=334,rowHeight=38;
int settingsX{},settingsY{},settingsW{},lineHeight{};
int hovered=-1,lastFontSize{};
int margin=0;
int opacity=workspace::fullOpacity,savedOpacity=workspace::fullOpacity;
float scale=1.f;
Scene scene;
bool resume=true,compact=false,searchExpanded=false;
bool failed=false,initialPosition=true,clearing=false;
bool moving=false,changingDpi=false,registrationChanged=false;
std::wstring waitingPage;
workspace::Placement placement;
WphHandle active{},lastVisited{};
struct Entry {
    WphHandle handle;
    std::wstring number,abbreviation,subtitle;
};
std::vector<Entry> entries;
std::vector<size_t> rows;
std::wstring notice,tipText;
HWND content{},page{},tip{};
HFONT bodyFont{};
HBRUSH railBrush{};
bool home() {return view==View::library;}
bool narrow() {return !home() && compact && !searchExpanded;}
int px(int n) {return int(std::round(n*scale));}
int units(int n) {return int(std::round(n/scale));}
int footerY() {return height-(home()?int(height*.076f):bottom);}
HWND ctrl(int id) {return GetDlgItem(panel,id);}
void move(HWND hwnd,int x,int y,int w,int h) {
    if(hwnd) MoveWindow(hwnd,px(x),px(y),px(w),px(h),FALSE);
}
void visible(int id,bool yes) {
    ShowWindow(ctrl(id),yes?SW_SHOWNA:SW_HIDE);
}
void child(int id,const wchar_t* cls,const wchar_t* title,DWORD style) {
    HWND w=CreateWindowExW(0,cls,title,WS_CHILD|WS_TABSTOP|style,0,0,0,0,panel,
        reinterpret_cast<HMENU>(INT_PTR(id)),instance,nullptr);
    if(!w) throw std::runtime_error("control creation failed");
}
bool keyboardSelection=false;
bool webReady=false,webParked=false,releaseWeb=false;
WebFailure webError;

// Only this native button can copy the fixed URL. No plugin-supplied URL,
// automatic navigation or installer launch is involved.
bool copyRuntimeLink() {
    constexpr wchar_t url[]=L"https://developer.microsoft.com/microsoft-edge/webview2/#download-section";
    auto data=GlobalAlloc(GMEM_MOVEABLE,sizeof(url));
    if(!data) return false;
    void* bytes=GlobalLock(data);
    if(!bytes) {GlobalFree(data);return false;}
    CopyMemory(bytes,url,sizeof(url));
    GlobalUnlock(data);
    bool copied=false;
    if(OpenClipboard(panel)) {
        copied=EmptyClipboard() && SetClipboardData(CF_UNICODETEXT,data);
        CloseClipboard();
    }
    if(!copied) GlobalFree(data);
    return copied;
}
WphHandle pendingRow{};
LRESULT CALLBACK guardPage(HWND w,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR) {
    CallbackScope scope;
    if(msg==WM_PARENTNOTIFY && LOWORD(wp)==WM_CREATE)
        SetWindowSubclass(HWND(lp),guardPage,3,0);
    if(msg==WM_NCDESTROY) RemoveWindowSubclass(w,guardPage,id);
    return DefSubclassProc(w,msg,wp,lp);
}
BOOL CALLBACK guardChild(HWND w,LPARAM error) {
    if(!SetWindowSubclass(w,guardPage,3,0)) *reinterpret_cast<bool*>(error)=true;
    return TRUE;
}
void stopPending() {
    pendingRow=0;
    KillTimer(panel,3);
}

bool save(const wchar_t* name,int value) {
    bool ok=WritePrivateProfileStringW(L"Hub",name,std::to_wstring(value).c_str(),settingsPath.c_str())!=FALSE;
    notice=ok?L"":tr(L"保存失败，请检查设置目录的写入权限。",L"Could not save. Check write permissions on the settings folder.");
    InvalidateRect(panel,nullptr,FALSE);
    return ok;
}
// Apply a single constant alpha to the top-level window. Child pages keep
// their own rendering and input. At 100% use the original non-layered path.
bool setPanelOpacity(int value) {
    value=workspace::clampOpacity(value);
    if(value==opacity) return true;
    const LONG_PTR style=GetWindowLongPtrW(panel,GWL_EXSTYLE);
    const bool layered=(style&WS_EX_LAYERED)!=0;
    if(value==workspace::fullOpacity) {
        if(layered && !SetWindowLongPtrW(panel,GWL_EXSTYLE,style&~LONG_PTR(WS_EX_LAYERED)))
            return false;
    } else {
        if(!layered && !SetWindowLongPtrW(panel,GWL_EXSTYLE,style|WS_EX_LAYERED)) return false;
        if(!SetLayeredWindowAttributes(panel,0,workspace::opacityAlpha(value),LWA_ALPHA)) {
            if(!layered) SetWindowLongPtrW(panel,GWL_EXSTYLE,style);
            return false;
        }
    }
    opacity=value;
    if(layered!=(value<workspace::fullOpacity))
        RedrawWindow(panel,nullptr,nullptr,RDW_INVALIDATE|RDW_FRAME|RDW_ALLCHILDREN);
    else InvalidateRect(panel,nullptr,FALSE);
    return true;
}
void commitOpacity() {
    if(opacity==savedOpacity) return;
    if(save(L"Opacity",opacity)) savedOpacity=opacity;
    else {
        setPanelOpacity(savedOpacity);
        SendMessageW(ctrl(Opacity),TBM_SETPOS,TRUE,opacity);
    }
}
void adjustOpacity(int value,bool preview) {
    if(!setPanelOpacity(value)) {
        notice=tr(L"无法调整面板不透明度，已保留原值。",L"Could not change opacity. The previous setting was kept.");
        InvalidateRect(panel,nullptr,FALSE);
    }
    if(!preview) commitOpacity();
    if(SendMessageW(ctrl(Opacity),TBM_GETPOS,0,0)!=opacity)
        SendMessageW(ctrl(Opacity),TBM_SETPOS,TRUE,opacity);
}
void rememberPlacement() {
    if(initialPosition || moving || changingDpi || !IsWindowVisible(panel) ||
       IsIconic(panel) || IsIconic(game)) return;
    RECT g{};
    WINDOWPLACEMENT wp{sizeof(wp)};
    if(!GetWindowRect(game,&g) || !GetWindowPlacement(panel,&wp) || IsRectEmpty(&wp.rcNormalPosition)) return;
    // WS_EX_TOOLWINDOW uses screen coordinates even for rcNormalPosition.
    auto current=workspace::Placement::capture(wp.rcNormalPosition,g,dpi,IsZoomed(panel)!=FALSE);
    if(current==placement) return;
    if(current.write(settingsPath.c_str())) placement=current;
    else log(L"Could not save WindowPlacement");
}
void rememberPage() {
    std::wstring key=L"catalog";
    if(resume && view==View::settings) key=L"settings";
    if(resume && view==View::plugin) key=workspace::pluginKey(plugins.at(active).id);
    if(!WritePrivateProfileStringW(L"Hub",L"LastPage",key.c_str(),settingsPath.c_str()))
        log(L"Could not save LastPage");
}
void fonts() {
    int size=px(14);
    if(size==lastFontSize) return;
    HFONT next=CreateFontW(-size,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,sans);
    if(!next) return;
    SendMessageW(ctrl(Search),WM_SETFONT,(WPARAM)next,FALSE);
    if(bodyFont) DeleteObject(bodyFont);
    bodyFont=next;lastFontSize=size;
}
void layout() {
    CallbackScope layoutScope;
    RECT r{};
    GetClientRect(panel,&r);
    if(!r.right || !r.bottom) return;
    scale=std::max(.58f*dpi/96.f,std::min(r.right/960.f,r.bottom/540.f));
    width=units(r.right);height=units(r.bottom);
    fonts();
    const bool mini=narrow();
    sidebar=mini?52:216;
    int inset=mini?5:14;
    int inner=sidebar-inset*2;
    homeWidth=std::min(340,int(width*.36f));
    homeX=std::max(32,(width-960)/2+54);
    homeY=(height-474)/2;
    int x=home()?homeX:inset;
    int y=home()?homeY+110:70;
    int w=home()?homeWidth:inner;
    int listY=y+(home()?48:36);
    int settingsTop=home()?listY+239:footerY()-44;
    rowHeight=home()?37:(mini?35:39);
    move(ctrl(Close),width-42,6,32,32);
    move(ctrl(Language),width-languageRight-languageWidth,7,languageWidth,30);
    move(ctrl(Catalog),inset,mini?33:7,mini?inner:inner-29,mini?30:55);
    move(ctrl(Fold),mini?inset:sidebar-inset-26,mini?3:16,mini?inner:26,29);
    move(ctrl(Find),x,y,mini?inner:27,28);
    move(ctrl(Search),x+31,y+4,w-58,21);
    move(ctrl(Clear),x+w-25,y+2,25,22);
    HWND list=ctrl(Library);
    int itemHeight=std::max(1,px(rowHeight));
    if(SendMessageW(list,LB_GETITEMHEIGHT,0,0)!=itemHeight)
        SendMessageW(list,LB_SETITEMHEIGHT,0,itemHeight);
    int listH=home()?6*itemHeight:std::max(1,(px(settingsTop-listY-6)/itemHeight))*itemHeight;
    int visibleRows=std::max(1,std::min(int(rows.size()),listH/itemHeight));
    MoveWindow(list,px(x),px(listY),px(w),visibleRows*itemHeight,FALSE);
    move(ctrl(Settings),x,settingsTop,home()?159:w,35);
    settingsW=std::min(700,width-sidebar-92);
    settingsX=sidebar+(width-sidebar-settingsW)/2;
    settingsY=top+26;
    lineHeight=std::min(54,(footerY()-settingsY-110)/7);
    int keyY=settingsY+42+(lineHeight-30)/2;
    int edge=settingsX+settingsW;
    move(ctrl(Binding),edge-332,keyY,99,30);
    move(ctrl(SecondKey),edge-217,keyY,99,30);
    move(ctrl(RemoveKey),edge-118,keyY,27,30);
    move(ctrl(ResetKeys),edge-88,keyY,88,30);
    int group=settingsY+100+lineHeight;
    move(ctrl(Startup),edge-46,group+lineHeight*5+(lineHeight-26)/2,46,26);
    move(ctrl(Resume),settingsX+settingsW-46,group+(lineHeight-26)/2,46,26);
    move(ctrl(Compact),settingsX+settingsW-46,group+lineHeight+(lineHeight-26)/2,46,26);
    move(ctrl(ReleaseWeb),edge-46,group+lineHeight*4+(lineHeight-26)/2,46,26);
    move(ctrl(Inset),settingsX+settingsW-222,group+lineHeight*2+(lineHeight-29)/2,171,29);
    move(ctrl(Opacity),edge-222,group+lineHeight*3+(lineHeight-29)/2,171,29);
    move(ctrl(ResetOpacity),edge-323,group+lineHeight*3+(lineHeight-28)/2,88,28);
    move(ctrl(Action),settingsX,top+171,180,36);
    move(ctrl(CopyRuntimeLink),settingsX+192,top+171,180,36);
    const int gap=MulDiv(margin,dpi,96);
    // Leave the right hit target with the frame even for zero-margin child
    // and WebView pages. Their own HWND would otherwise consume this edge.
    const int rightGap=IsZoomed(panel)?gap:std::max(gap,px(5));
    web::size({px(sidebar)+gap,px(top)+gap,r.right-rightGap,px(top)+px(footerY()-top)-gap});
    if(content) {
        MoveWindow(content,px(sidebar)+gap,px(top)+gap,
            std::max(1,int(r.right)-px(sidebar)-gap-rightGap),
            std::max(1,px(footerY()-top)-gap*2),FALSE);
        if(page) {GetClientRect(content,&r);MoveWindow(page,0,0,r.right,r.bottom,FALSE);}
    }
    RedrawWindow(panel,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
}
void updateControls() {
    CallbackScope scope;
    bool prefs=view==View::settings;
    bool action=view==View::plugin && active && (failed || plugins.at(active).open);
    layout();
    visible(Language,true);visible(Close,true);visible(Settings,true);
    visible(Fold,!home());visible(Catalog,!home());
    visible(Find,true);visible(Search,!narrow() && !plugins.empty());
    visible(Clear,!narrow() && GetWindowTextLengthW(ctrl(Search))>0);
    visible(Library,!rows.empty());
    for(int id:{Binding,SecondKey,RemoveKey,ResetKeys,Resume,Compact,Inset,Opacity,ResetOpacity,ReleaseWeb,Startup}) visible(id,prefs);
    EnableWindow(ctrl(ReleaseWeb),resume);
    visible(Action,action);
    visible(CopyRuntimeLink,action && webError.missingSecurityInterface);
    SetWindowTextW(ctrl(Action),failed?tr(L"重新打开",L"Try again"):tr(L"打开插件窗口",L"Open window"));
    SetWindowTextW(ctrl(Fold),narrow()?tr(L"展开侧栏",L"Expand sidebar"):tr(L"收起侧栏",L"Collapse sidebar"));
    RedrawWindow(panel,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
}
bool contains(const wchar_t* hay,const wchar_t* needle) {
    return !*needle || FindNLSStringEx(LOCALE_NAME_USER_DEFAULT,FIND_FROMSTART|NORM_IGNORECASE,
        hay,-1,needle,-1,nullptr,nullptr,nullptr,0)>=0;
}

void buildIndex(WphHandle omit,bool en=english()) {
    std::vector<Entry> next;
    next.reserve(plugins.size());
    std::map<std::wstring,int> prefixes,names;
    for(auto& [key,p]:plugins) {
        if(key==omit) continue;
        auto shortName=p.title(en).substr(0,2);
        if(!shortName.empty() && IS_HIGH_SURROGATE(shortName.back())) shortName.pop_back();
        prefixes[shortName]++;names[p.title(en)]++;
        next.push_back({key,L"",shortName,std::wstring(p.id.begin(),p.id.end())});
    }
    std::sort(next.begin(),next.end(),[en](const Entry& a,const Entry& b){
        const auto& x=plugins.at(a.handle);const auto& y=plugins.at(b.handle);
        return x.title(en)==y.title(en)?x.id<y.id:x.title(en)<y.title(en);
    });
    for(size_t i=0;i<next.size();i++) {
        auto& e=next[i];
        e.number=(i<9?L"0":L"")+std::to_wstring(i+1);
        if(prefixes[e.abbreviation]>1 || e.abbreviation.find_first_not_of(L"0123456789")==std::wstring::npos)
            e.abbreviation=e.number;
        if(names[plugins.at(e.handle).title(en)]==1) {
            for(auto& ch:e.subtitle) {
                if(ch==L'-'||ch==L'_'||ch==L'.') ch=L' ';
                else if(ch>=L'a' && ch<=L'z') ch-=32;
            }
        }
    }
    rows.reserve(next.size());
    rows.clear();hovered=-1;
    entries.swap(next);
}
void resetSearch() {
    clearing=true;
    SetWindowTextW(ctrl(Search),L"");
    clearing=false;
    searchExpanded=false;
}
void refreshRows(bool resize=true) {
    CallbackScope scope;
    stopPending();
    wchar_t query[129]{};
    GetWindowTextW(ctrl(Search),query,129);
    hovered=-1;
    if(tip) SendMessageW(tip,TTM_POP,0,0);
    HWND list=ctrl(Library);
    SendMessageW(list,WM_SETREDRAW,FALSE,0);
    SendMessageW(list,LB_RESETCONTENT,0,0);
    rows.clear();
    for(size_t i=0;i<entries.size();i++) {
        auto& e=entries[i];const auto& p=plugins.at(e.handle);
        std::wstring id(p.id.begin(),p.id.end());
        if(!contains(p.title(false).c_str(),query) && !contains(p.title(true).c_str(),query) &&
           !contains(id.c_str(),query) && !contains(e.subtitle.c_str(),query))
            continue;
        rows.push_back(i);
        SendMessageW(list,LB_ADDSTRING,0,(LPARAM)p.title().c_str());
        if(e.handle==active || (home() && e.handle==lastVisited)) {
            SendMessageW(list,LB_SETCURSEL,rows.size()-1,0);
        }
    }
    SendMessageW(list,WM_SETREDRAW,TRUE,0);
    if(resize) layout();
    visible(Library,!rows.empty());
    visible(Clear,*query!=0 && !narrow());
    InvalidateRect(list,nullptr,TRUE);
    InvalidateRect(panel,nullptr,FALSE);
}
void clearPage() {
    CallbackScope scope;
    web::close();webReady=false;webParked=false;webError={};
    HWND previous=content;
    content=nullptr;page=nullptr;
    if(previous) DestroyWindow(previous);
}
void mount() {
    CallbackScope transition;
    clearPage();
    const auto p=plugins.at(active);
    failed=false;
    if(!p.root.empty()) {
        web::mount(active,p.root,p.message!=nullptr);return;
    }
    content=CreateWindowExW(WS_EX_CONTROLPARENT,L"STATIC",L"",WS_CHILD|WS_CLIPCHILDREN|WS_CLIPSIBLINGS,
        0,0,0,0,panel,nullptr,instance,nullptr);
    layout();
    HWND candidate{};
    if(content) {
        CallbackScope scope;
        try {candidate=p.create(content,p.context);} catch (...) {}
    }
    if(!candidate || !IsWindow(candidate) || GetParent(candidate)!=content ||
       !(GetWindowLongPtrW(candidate,GWL_STYLE)&WS_CHILD) ||
       GetWindowThreadProcessId(candidate,nullptr)!=GetCurrentThreadId()) {
        clearPage();failed=true;log(L"Page creation failed: "+p.title());
    } else {
        bool error=!SetWindowSubclass(candidate,guardPage,3,0);
        EnumChildWindows(candidate,guardChild,reinterpret_cast<LPARAM>(&error));
        if(error) {clearPage();failed=true;return;}
        page=candidate;failed=false;
        RECT r{};GetClientRect(content,&r);MoveWindow(page,0,0,r.right,r.bottom,TRUE);
        ShowWindow(page,SW_SHOWNA);ShowWindow(content,SW_SHOWNA);
    }
}

void bindingLabels() {
    const auto& keys=shortcuts.keys;
    SetWindowTextW(ctrl(Binding),shortcuts.recording==Binding?tr(L"请按键…",L"Press a key…"):Shortcuts::name(keys.first).c_str());
    SetWindowTextW(ctrl(SecondKey),shortcuts.recording==SecondKey?tr(L"请按键…",L"Press a key…"):Shortcuts::name(keys.second).c_str());
    EnableWindow(ctrl(RemoveKey),keys.second!=0);
    InvalidateRect(ctrl(Binding),nullptr,FALSE);InvalidateRect(ctrl(SecondKey),nullptr,FALSE);
    InvalidateRect(panel,nullptr,FALSE);
}
void translateControls() {
    SetWindowTextW(ctrl(Language),tr(L"English",L"中文"));
    SetWindowTextW(ctrl(Settings),tr(L"平台设置",L"Settings"));
    SetWindowTextW(ctrl(Close),tr(L"关闭",L"Close"));
    SetWindowTextW(ctrl(CopyRuntimeLink),tr(L"复制微软下载链接",L"Copy Microsoft link"));
    SetWindowTextW(ctrl(RemoveKey),tr(L"移除第二按键",L"Remove second key"));
    SetWindowTextW(ctrl(ResetKeys),tr(L"恢复默认",L"Reset"));
    SetWindowTextW(ctrl(Startup),tr(L"启动时显示快捷键提示",L"Show a shortcut reminder at startup"));
    SetWindowTextW(ctrl(Catalog),tr(L"插件目录",L"Plugins"));
    SetWindowTextW(ctrl(Find),tr(L"搜索插件",L"Search plugins"));
    SetWindowTextW(ctrl(Clear),tr(L"清空搜索",L"Clear search"));
    SetWindowTextW(ctrl(Resume),tr(L"再次唤起时返回上次页面（包括重启游戏后）",L"Remember the last page across sessions"));
    SetWindowTextW(ctrl(Compact),tr(L"使用精简侧栏",L"Compact sidebar"));
    SetWindowTextW(ctrl(ReleaseWeb),tr(L"收起 10 秒后强制释放网页",L"Unload all web pages after 10 seconds in the background"));
    SetWindowTextW(ctrl(Inset),tr(L"插件页外边距",L"Plugin page margins"));
    SetWindowTextW(ctrl(Opacity),tr(L"面板不透明度",L"Panel opacity"));
    SetWindowTextW(ctrl(ResetOpacity),tr(L"恢复 100%",L"Reset 100%"));
    bindingLabels();
}
void switchLanguage() {
    CallbackScope scope;
    const bool en=!english();
    // Rebuild only the directory. Keep the active HWND, browser generation,
    // plugin state, search string and stable page IDs intact.
    try {buildIndex(0,en);}
    catch(...) {log(L"Could not rebuild the localized plugin list");return;}
    language.store(en?WPH_LANG_EN:WPH_LANG_ZH);
    notice.clear();
    if(!WritePrivateProfileStringW(L"Hub",L"Language",en?L"en":L"zh",settingsPath.c_str())) {
        log(L"Could not save Language");
        notice=tr(L"保存失败，请检查设置目录的写入权限。",L"Could not save. Check write permissions on the settings folder.");
    }
    translateControls();
    refreshRows(false);
    updateControls();
    for(const auto& [handle,p]:plugins) notifyLanguage(handle,p);
    if(webReady) PostMessageW(panel,web::wake,0,0);
}
void cancelRecording() {
    if(!shortcuts.recording) return;
    shortcuts.recording=0;shortcuts.sample();notice.clear();bindingLabels();
}
void selectView(View next,WphHandle handle=0,bool restoring=false) {
    if(inCallback || (handle && !plugins.contains(handle))) return;
    CallbackScope transition;
    if(view==View::settings) commitOpacity();
    waitingPage.clear();
    cancelRecording();stopPending();
    if(handle && active==handle && view==next) {
        resetSearch();refreshRows(false);updateControls();return;
    }
    view=next;active=handle;failed=false;notice.clear();
    // Record explicit navigation here. Cleanup, unregister and WebView
    // parking can all happen during shutdown and must not erase it.
    if(resume && !restoring) rememberPage();
    clearPage();
    if(handle) lastVisited=handle;
    resetSearch();
    if(handle && !plugins.at(handle).open) mount();
    if(view==View::settings) bindingLabels();
    refreshRows(false);
    updateControls();
    if(!GetFocus() || !IsWindowVisible(GetFocus())) SetFocus(rows.empty()?ctrl(Settings):ctrl(Library));
}
void restorePage() {
    if(waitingPage.empty() || !resume || !home() || inCallback) return;
    registrationChanged=false;
    if(waitingPage==L"settings") {selectView(View::settings,0,true);return;}
    // Resolve again outside the registration callback. Never invoke an
    // independent window's open callback when restoring its entry.
    for(const auto& [handle,p]:plugins) {
        if(workspace::pluginKey(p.id)==waitingPage) {
            selectView(View::plugin,handle,true);
            return;
        }
    }
}
void search() {
    waitingPage.clear();
    if(plugins.empty()) return;
    if(narrow()) {
        searchExpanded=true;updateControls();
    }
    SetFocus(ctrl(Search));SendMessageW(ctrl(Search),EM_SETSEL,0,-1);
}
void openRow(size_t index) {
    if(index<rows.size()) selectView(View::plugin,entries[rows[index]].handle);
}
void hide() {
    CallbackScope transition;
    commitOpacity();
    stopPending();cancelRecording();
    bool hadFocus=GetForegroundWindow()==panel;
    ShowWindow(panel,SW_HIDE);
    if(hadFocus && IsWindow(game)) SetForegroundWindow(game);
}
void show() {
    int command=SW_SHOW;
    if(initialPosition) {
        RECT g{};GetWindowRect(game,&g);
        auto monitor=MonitorFromWindow(game,MONITOR_DEFAULTTONEAREST);
        MONITORINFO info{sizeof(info)};
        if(!GetMonitorInfoW(monitor,&info)) info.rcWork=g;
        if(MonitorFromWindow(panel,MONITOR_DEFAULTTONEAREST)!=monitor)
            SetWindowPos(panel,nullptr,info.rcWork.left,info.rcWork.top,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
        dpi=compat::windowDpi(panel);
        auto r=placement.fit(g,info.rcWork,dpi);
        SetWindowPos(panel,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,
            SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOCOPYBITS);
        if(placement.maximized) command=SW_SHOWMAXIMIZED;
    }
    restorePage();
    if(!resume && !failed && !home()) selectView(View::library);
    CallbackScope transition;
    ShowWindow(panel,command);initialPosition=false;SetForegroundWindow(panel);
    overlays::tick(shortcuts);
    SetFocus(view==View::settings?ctrl(Binding):(plugins.empty()?ctrl(Settings):ctrl(Library)));
}
void performAction() {
    if(inCallback || view!=View::plugin) return;
    CallbackScope transition;
    const auto p=plugins.at(active);
    if(!p.open) mount();
    else {
        hide();
        BOOL accepted=FALSE;
        {CallbackScope scope;try {accepted=p.open(game,p.context);} catch (...) {}}
        failed=!accepted;
        if(failed) {show();log(L"Window request failed: "+p.title());}
    }
    updateControls();
}
void saveKeys(Shortcuts::Pair keys) {
    shortcuts.recording=0;
    if(shortcuts.store(settingsPath,keys)) notice=tr(L"已保存，按 ",L"Saved. Press ")+shortcuts.text()+tr(L" 开关平台。",L" to toggle the Hub.");
    else notice=tr(L"保存失败，请检查设置目录的写入权限。",L"Could not save. Check write permissions on the settings folder.");
    bindingLabels();
}
void record(int id) {
    if(shortcuts.recording==id) {cancelRecording();return;}
    SetFocus(ctrl(id));shortcuts.recording=id;
    notice=tr(L"按下一个键完成绑定，Esc 取消。",L"Press a key to bind it, or Esc to cancel.");
    bindingLabels();
}
void acceptKey(int vk) {
    if(vk==VK_ESCAPE) {cancelRecording();return;}
    auto pair=shortcuts.keys;
    int& selected=shortcuts.recording==Binding?pair.first:pair.second;
    if(!Shortcuts::plain(false) || !Shortcuts::allowed(vk)) {
        notice=tr(L"请选择单个按键，Esc 取消。",L"Choose a single key, or press Esc to cancel.");
    } else if(selected!=vk && pair.has(vk)) {
        notice=tr(L"另一个位置已使用这个键，请换一个键。",L"This key is already bound. Choose another key.");
    } else {
        selected=vk;saveKeys(pair);return;
    }
    InvalidateRect(panel,nullptr,FALSE);
}
bool editable(HWND w) {
    wchar_t name[64]{};GetClassNameW(w,name,64);
    return w==ctrl(Search) || !_wcsicmp(name,L"Edit") || !_wcsnicmp(name,L"RichEdit",8);
}
bool usable(int vk,HWND focus) {
    return shortcuts.keys.has(vk) && !(Shortcuts::typingKey(vk) && editable(focus));
}
void pollKey() {
    bool edge=shortcuts.sample();
    if(!edge || inCallback || shortcuts.recording || IsIconic(game) || !Shortcuts::plain(true)) return;
    HWND fg=GetForegroundWindow();
    if(!fg || (fg!=game && fg!=panel && GetAncestor(fg,GA_ROOTOWNER)!=game)) return;
    if(IsWindowVisible(panel) && (fg==panel || fg==game)) {
        if(fg==panel) {
            // Native key messages arrive through our own pump. Limit polling
            // to the browser, which may own an out-of-process keyboard focus.
            if(!webReady || editable(GetFocus())) return;
        }
        hide();
    } else show();
}

void animate() {
    if(!home() || !IsWindowVisible(panel) || IsIconic(game)) return;
    if(IsIconic(panel)) return;
    POINT p{};GetCursorPos(&p);ScreenToClient(panel,&p);
    float targetX=std::clamp(2.f*p.x/px(width)-1.f,-1.f,1.f);
    float targetY=std::clamp(2.f*p.y/px(height)-1.f,-1.f,1.f);
    ULONGLONG now=GetTickCount64();
    static auto last=now;
    float dt=std::min(.08f,(now-last)*.001f);
    last=now;
    scene.seconds+=dt;
    scene.mouseX+=(targetX-scene.mouseX)*(1-std::exp(-5*dt));
    scene.mouseY+=(targetY-scene.mouseY)*(1-std::exp(-5*dt));
    InvalidateRect(panel,nullptr,FALSE);
}
constexpr auto center=DWRITE_TEXT_ALIGNMENT_CENTER;
constexpr auto right=DWRITE_TEXT_ALIGNMENT_TRAILING;
void footer(Canvas c) {
    int y=footerY();
    float baseline=float(height-y);
    D2D1_MATRIX_3X2_F saved;
    c.target->GetTransform(&saved);
    c.target->SetTransform(Matrix3x2F::Translation(19,0)*saved);
    c.scaleMark(width-38.f,float(y),11);
    c.target->SetTransform(saved);
    float x=width-28.f;
    float size=home()?13.f:11.5f;
    for(int index:{1,0}) {
        auto legend=index?tr(L"返回游戏",L"Back to game"):tr(L"开关",L"Toggle");
        std::wstring vk=index?L"Esc":shortcuts.text();
        float n=size*(english()?(index?7.8f:4.1f):(index?4.25f:2.25f));
        x-=n;
        c.label(legend,box(x,y+1.f,n,baseline),size,home()?white:ink,serif,800,center);
        float keyW=std::max(2.8f,vk.size()*.68f+.6f)*size;
        float keyY=y+(baseline-size*1.32f)*.5f+1;
        x-=keyW+4;
        c.polygon({{x+3,keyY},{x+keyW,keyY},{x+keyW-3,keyY+size*1.32f},{x,keyY+size*1.32f}},
                  home()?white:blue);
        c.label(vk,box(x,keyY-1,keyW,size*1.36f),size,home()?blue:white,sans,700,center);
        x-=19;
    }
}
void paintSettings(Canvas c) {
    float x=float(settingsX),w=float(settingsW);
    int y=settingsY,h=lineHeight;
    auto section=[&](const wchar_t* text,int offset) {
        c.label(text,box(x,offset,w,32),20,ink,serif,900);
        c.stroke(x,offset+37.f,x+w,offset+37.f,blue,1.5f);
    };
    section(tr(L"快捷键",L"Shortcuts"),y);
    c.label(tr(L"唤起与收起平台",L"Show or hide Hub"),box(x,y+42,w-342,h),14,ink);
    c.label(L"/",box(x+w-233,y+41,16,h),14,muted,roman,600,center);
    section(tr(L"工作区",L"Workspace"),y+h+61);
    int start=y+100+h;
    const wchar_t* captions[]={tr(L"再次唤起时返回上次页面（包括重启游戏后）",L"Remember the last page across sessions"),tr(L"使用精简侧栏",L"Compact sidebar"),tr(L"插件页外边距",L"Plugin page margins")};
    for(int i=0;i<3;i++) {
        int row=start+h*i;
        c.label(captions[i],box(x,row,w-65,h),14,ink);
        c.stroke(x,float(row+h),x+w,float(row+h),line);
    }
    c.label(std::to_wstring(margin)+L" px",box(x+w-50,start+2*h,50,h),13,blue,roman,700,right);
    int opacityY=start+3*h;
    c.label(tr(L"面板不透明度",L"Panel opacity"),box(x,opacityY,102,h),14,ink);
    c.label(std::wstring(tr(L"最低 ",L"Minimum "))+std::to_wstring(workspace::minOpacity)+L"%",box(x+105,opacityY,w-435,h),12,muted);
    c.label(std::to_wstring(opacity)+L"%",box(x+w-50,opacityY,50,h),13,blue,roman,700,right);
    c.stroke(x,float(opacityY+h),x+w,float(opacityY+h),line);
    int idleY=start+4*h;
    c.label(tr(L"收起 10 秒后强制释放网页",L"Unload all web pages after 10 seconds in the background"),box(x,idleY+2,w-65,h*.54f),14,ink);
    c.label(!resume?tr(L"已关闭返回上次页面，收起时会直接释放网页。",L"Page memory is off. Hiding the Hub unloads the page immediately."):
        (releaseWeb?tr(L"重新打开时会加载页面，未保存的内容可能丢失。",L"Pages reload when reopened. Unsaved changes may be lost."):tr(L"默认只释放插件确认可恢复的网页，其余网页休眠。",L"Only pages that can restore their state unload. Others go to sleep.")),
        box(x,idleY+h*.51f,w-65,h*.44f),11.5f,muted);
    c.stroke(x,float(idleY+h),x+w,float(idleY+h),line);
    c.label(tr(L"启动时显示快捷键提示",L"Show a shortcut reminder at startup"),box(x,idleY+h,w-65,h),14,ink);
    c.stroke(x,float(idleY+2*h),x+w,float(idleY+2*h),line);
    c.label(notice.empty()?tr(L"点击键名重新绑定。移除第二个键后，只使用第一个键。",L"Click a key to rebind it. Remove the second key to use just one."):notice,
        box(x,y+39+h,w,21),12,shortcuts.recording?blue:muted);
}
void paint(Canvas c) {
    c.target->Clear(ColorF(paper));
    if(home()) {
        scene.draw(c,float(width),float(height));
        float titleSize=homeWidth*.193f;
        c.compass(homeX+homeWidth*.745f,homeY+titleSize*.47f,1.25f*titleSize);
        c.title(float(homeX),float(homeY),titleSize);
    } else {
        if(!narrow()) Scene{}.draw(c,float(sidebar),float(footerY()),true);
        c.fill(box(sidebar,top,width-sidebar,footerY()-top),paper);
        c.stroke(float(sidebar),0,float(sidebar),float(footerY()),line);
        c.stroke(float(sidebar),top,float(width),top,line);
        c.fill(box(sidebar+22,14,3,18),blue);
        std::wstring title=tr(L"平台设置",L"Settings"),version=WPH_RELEASE_W;
        if(view==View::plugin) {
            auto& p=plugins.at(active);
            title=p.title();version=p.version;
        }
        int versionX=width-versionRight-116;
        c.label(title,box(sidebar+35,0,versionX-sidebar-43,top),19,ink,serif,900);
        c.label(version,box(versionX,0,116,top),12,muted,sans,400,right);
        if(view==View::settings) paintSettings(c);
        else if(!page && !webReady) {
            const auto& p=plugins.at(active);
            auto heading=failed?tr(L"未能打开插件",L"Unable to open plugin"):(p.open?tr(L"独立窗口",L"Separate window"):tr(L"正在打开网页…",L"Loading page…"));
            if(webError.missingSecurityInterface) heading=tr(L"需要更新 WebView2 Runtime",L"WebView2 Runtime update required");
            c.label(heading,box(settingsX,top+46,settingsW,36),23,ink,serif,900);
            auto desc=failed?(webError?webError.text():tr(L"请重试，或检查该插件的运行日志。",L"Try again or check the plugin log.")):p.details();
            c.label(desc,box(settingsX,top+86,settingsW,82),14,muted,sans,400,DWRITE_TEXT_ALIGNMENT_LEADING,0,true);
        }
    }
    if(!narrow()) {
        int x=home()?homeX:14,w=home()?homeWidth:sidebar-28,y=home()?homeY+110:70;
        c.stroke(float(x),y+28.f,float(x+w),y+28.f,blue,1);
        if(plugins.empty()) c.label(tr(L"搜索插件",L"Search plugins"),box(x+31,y,w-36,26),15,muted,serif,700);
        if(rows.empty()) {
            c.label(plugins.empty()?tr(L"暂无接入插件",L"No plugins yet"):tr(L"没有匹配的插件",L"No matching plugins"),box(x+3,y+49,w-6,34),
                home()?17.f:14.f,ink,serif,700);
            if(plugins.empty() && home()) c.label(tr(L"支持 World Plugin Hub 的插件会在这里显示。",L"Compatible plugins will appear here."),box(x+3,y+83,w-8,34),13,muted);
        }
    }
    footer(c);
}
void drawRow(Canvas c,const DRAWITEMSTRUCT& d,int w,int h) {
    if(d.itemID>=rows.size()) return;
    const Entry& e=entries[rows[d.itemID]];
    const auto& p=plugins.at(e.handle);
    bool hover=hovered==int(d.itemID);
    int selected=int(SendMessageW(d.hwndItem,LB_GETCURSEL,0,0));
    bool chosen=home()?(hovered>=0?hover:((selected<0?0:selected)==int(d.itemID))):(pendingRow?e.handle==pendingRow:e.handle==active);
    Color fg=chosen?white:ink;
    if(chosen) c.flag(float(w),float(h),blue,true);
    else {
        if(hover) c.flag(float(w),float(h),0xe3ebff);
        c.stroke(0,h-1.f,w-2.f,h-1.f,line,.6f);
    }
    if(narrow()) {
        c.label(e.abbreviation,box(0,0,w,h),14,fg,serif,800,center);
        return;
    }
    int offset=home()?46:29;
    c.label(e.number,box(0,0,offset-5,h),home()?17.f:12.f,chosen?white:blue,roman,700,center);
    int end=w-(p.open || chosen?39:10);
    if(home() && !english() && p.title().size()<=8) {
        int titleW=int(p.title().size())*19+6;
        c.label(p.title(),box(offset,0,titleW,h),19,fg,serif,900);
        c.label(e.subtitle,box(offset+titleW+9,1,end-offset-titleW-9,h),10,fg,roman,700,
                DWRITE_TEXT_ALIGNMENT_LEADING,1.55f);
    } else {
        c.label(p.title(),box(offset,2,end-offset,21),14,fg,serif,850);
        c.label(e.subtitle,box(offset,21,end-offset,13),9,chosen?white:muted,roman,700);
    }
    if(p.open) c.label(L"↗",box(w-38,1,29,h-2),16,chosen?white:blue,sans,500,center);
    else if(chosen) for(int i=0;i<3;i++) {
        float x=w-33.f+i*6.5f,y=h*.48f;
        c.polygon({{x,y-3.5f},{x+4.6f,y},{x,y+3.5f}},white);
    }
}
// Keep a stable target across both scripts. The cut follows the directory flags.
void languageButton(Canvas c,float w,float h,bool hot,bool pressed) {
    const auto accent=pressed?0x0b278dU:blue;
    const auto face=hot?accent:0xf5f8ffU;
    const auto emblem=hot?white:accent;
    const auto pen=hot?accent:white;
    c.target->Clear(ColorF(face));
    c.target->DrawRectangle(box(.5,.5,w-1,h-1),c.color(accent,hot?1.f:.3f),1);
    c.polygon({{0,0},{37,0},{30,h},{0,h}},emblem);
    c.stroke(40,0,33,h,emblem,1,hot?.65f:.45f);

    // A meridian and a four-point star echo the survey marks on the cover.
    float x=16.5f,y=h*.5f;
    c.circle(x,y,7.5f,pen,1.15f);
    c.target->DrawEllipse(Ellipse(Point2F(x,y),3.5f,7.5f),c.color(pen,.94f),1);
    c.stroke(x-7.5f,y,x+7.5f,y,pen,1);
    x+=6.5f;y-=6;
    c.dot(x,y,3.4f,emblem);
    c.polygon({{x,y-4.6f},{x+1,y-1},{x+4.2f,y},{x+1,y+1},
               {x,y+4.6f},{x-1,y+1},{x-4.2f,y},{x-1,y-1}},pen);
    const bool zh=english();
    c.label(zh?L"中文":L"English",box(37,pressed?1:0,w-39,h),
            zh?14.f:15.f,hot?white:0x102760,zh?serif:roman,zh?800:700,center,zh?1.4f:.22f);
}
LRESULT CALLBACK languageProc(HWND w,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR tracking) {
    if(msg==WM_SETCURSOR) {SetCursor(LoadCursorW(nullptr,IDC_HAND));return TRUE;}
    if(msg==WM_MOUSEMOVE && !tracking) {
        TRACKMOUSEEVENT event{sizeof(event),TME_LEAVE,w,0};
        if(TrackMouseEvent(&event)) SetWindowSubclass(w,languageProc,id,1);
        InvalidateRect(w,nullptr,FALSE);
    } else if(msg==WM_MOUSELEAVE) {
        SetWindowSubclass(w,languageProc,id,0);
        InvalidateRect(w,nullptr,FALSE);
    } else if(msg==WM_NCDESTROY) RemoveWindowSubclass(w,languageProc,id);
    return DefSubclassProc(w,msg,wp,lp);
}
void drawItem(const DRAWITEMSTRUCT& d) {
    Canvas c;
    if(!beginItem(d,scale,c)) return;
    int w=units(d.rcItem.right-d.rcItem.left),h=units(d.rcItem.bottom-d.rcItem.top);
    c.target->Clear(ColorF(paper));
    int id=d.CtlID;
    POINT cursor{};GetCursorPos(&cursor);
    bool hover=WindowFromPoint(cursor)==d.hwndItem || (d.itemState&ODS_SELECTED);
    switch(id) {
    case Library:drawRow(c,d,w,h);break;
    case Catalog:
        if(narrow()) c.label(L"\ue80f",box(0,0,w,h),16,ink,symbol,400,center);
        else c.title(0,6,23);
        break;
    case Language:
        languageButton(c,float(w),float(h),hover,(d.itemState&ODS_SELECTED)!=0);
        break;
    case Close:case Clear: {
        float s=id==Close?5.5f:4,x=w*.5f,y=h*.5f;
        bool dark=home() && id==Close;
        if(dark) c.target->Clear(ColorF(hover?blue:0x334d7c));
        Color color=dark?white:(hover?blue:ink);
        c.stroke(x-s,y-s,x+s,y+s,color,1.4f);c.stroke(x-s,y+s,x+s,y-s,color,1.4f);
        break;
    }
    case Binding:case SecondKey: {
        wchar_t label[64]{};GetWindowTextW(d.hwndItem,label,64);
        bool activeKey=shortcuts.recording==id;
        c.flag(float(w),float(h),activeKey?blue:(hover?0xd3e1ff:0xe5edff));
        c.label(label,box(0,0,w-4,h),13,activeKey?white:blue,sans,700,center);
        break;
    }
    case RemoveKey: {
        float x=w*.5f,y=h*.5f;
        auto col=shortcuts.keys.second?(hover?blue:ink):line;
        c.stroke(x-4,y-4,x+4,y+4,col,1.3f);c.stroke(x+4,y-4,x-4,y+4,col,1.3f);
        break;
    }
    case Fold:c.label(narrow()?L"\ue76c":L"\ue76b",box(0,0,w,h),13,blue,symbol,400,center);break;
    case Find: {
        float x=w*.5f-2,y=h*.5f-2;
        c.circle(x,y,6.6f,blue,1.9f);
        c.stroke(x+5,y+5,x+11,y+11,blue,2);
        break;
    }
    case Settings: {
        bool on=view==View::settings;
        if(on) c.flag(float(w),float(h),blue);
        c.label(L"\ue713",box(0,0,narrow()?w:28,h),home()?19.f:16.f,on?white:blue,symbol,600,center);
        if(!narrow()) c.label(tr(L"平台设置",L"Settings"),box(33,0,w-36,h),home()?17.f:14.f,on?white:ink,serif,800);
        break;
    }
    case Startup:case Resume:case Compact:case ReleaseWeb: {
        bool on=id==Startup?showHint:id==Resume?resume:(id==Compact?compact:(releaseWeb && resume));
        c.target->FillRoundedRectangle(RoundedRect(box(3,3,w-6,h-6),10,10),c.color(on?blue:0x94a3bb));
        c.dot(on?w-13.f:13.f,h*.5f,7,white);break;
    }
    default: {
        wchar_t label[64]{};GetWindowTextW(d.hwndItem,label,64);
        c.flag(float(w),float(h),hover?0x2253ea:blue);
        c.label(label,box(0,0,w-4,h),14,white,sans,500,center);
    }
    }
    if((d.itemState&ODS_FOCUS) && !(d.itemState&ODS_NOFOCUSRECT))
        c.target->DrawRectangle(box(1,1,w-2,h-2),c.color(blue,.5f),1);
    endItem();
}
LRESULT CALLBACK editProc(HWND window,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR) {
    if(msg==WM_PAINT && GetFocus()!=window && !GetWindowTextLengthW(window)) {
        PAINTSTRUCT ps{};
        HDC dc=BeginPaint(window,&ps);
        DRAWITEMSTRUCT item{};
        item.hDC=dc;GetClientRect(window,&item.rcItem);
        Canvas c;
        if(beginItem(item,scale,c)) {
            c.target->Clear(ColorF(paper));
            c.label(tr(L"搜索插件",L"Search plugins"),box(0,-1,home()?200:126,22),home()?16.f:14.f,home()?ink:muted,serif,700);
            endItem();
        }
        EndPaint(window,&ps);return 0;
    }
    if(msg==WM_SETFOCUS || msg==WM_KILLFOCUS) InvalidateRect(window,nullptr,TRUE);
    return DefSubclassProc(window,msg,wp,lp);
}
void tooltip(HWND list) {
    tip=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,
        CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,panel,nullptr,instance,nullptr);
    if(!tip) return;
    TOOLINFOW info{sizeof(info)};
    info.uFlags=TTF_SUBCLASS|TTF_IDISHWND;
    info.hwnd=panel;info.uId=(UINT_PTR)list;info.lpszText=LPSTR_TEXTCALLBACKW;
    SendMessageW(tip,TTM_ADDTOOLW,0,(LPARAM)&info);
    info.uId=(UINT_PTR)ctrl(Language);
    info.lpszText=const_cast<LPWSTR>(L"语言 / Language");
    SendMessageW(tip,TTM_ADDTOOLW,0,(LPARAM)&info);
    SendMessageW(tip,TTM_SETMAXTIPWIDTH,0,px(340));
    SendMessageW(tip,TTM_SETDELAYTIME,TTDT_INITIAL,360);
}
LRESULT CALLBACK listProc(HWND window,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR) {
    if(msg==WM_LBUTTONDOWN || msg==WM_KEYDOWN || msg==WM_MOUSEWHEEL || msg==WM_VSCROLL)
        waitingPage.clear();
    if(msg==WM_KEYDOWN || msg==WM_CHAR) {
        keyboardSelection=true;
        auto result=DefSubclassProc(window,msg,wp,lp);
        keyboardSelection=false;
        return result;
    }
    if(msg==WM_MOUSEMOVE || msg==WM_MOUSELEAVE) {
        int index=-1;
        if(msg==WM_MOUSEMOVE) {
            TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,window,0};
            TrackMouseEvent(&track);
            auto hit=SendMessageW(window,LB_ITEMFROMPOINT,0,lp);
            if(!HIWORD(hit) && LOWORD(hit)<rows.size()) {
                RECT r{};
                SendMessageW(window,LB_GETITEMRECT,LOWORD(hit),(LPARAM)&r);
                if(PtInRect(&r,{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)})) index=LOWORD(hit);
            }
        }
        if(index!=hovered) {
            hovered=index;
            if(tip) SendMessageW(tip,TTM_POP,0,0);
            InvalidateRect(window,nullptr,FALSE);
        }
    }
    if(msg==WM_MOUSEWHEEL || msg==WM_VSCROLL) {
        hovered=-1;
        if(tip) SendMessageW(tip,TTM_POP,0,0);
    }
    return DefSubclassProc(window,msg,wp,lp);
}
void fold(bool on) {
    if(!save(L"Compact",on)) return;
    compact=on;resetSearch();refreshRows(false);updateControls();
    if(GetFocus()==ctrl(Search) && narrow()) SetFocus(ctrl(Fold));
}
void command(int id,int event) {
    if((id==Search && (event==EN_SETFOCUS || (event==EN_CHANGE && !clearing))) ||
       (id==Library && event==LBN_SELCHANGE)) waitingPage.clear();
    // A synchronous selection may arrive while COM pumps sent messages.
    // Preserve the latest target by handle, never an index or a plugin pointer.
    if(inCallback && id==Library && event==LBN_SELCHANGE) {
        size_t i=size_t(SendMessageW(ctrl(Library),LB_GETCURSEL,0,0));
        if(i<rows.size()) {pendingRow=entries[rows[i]].handle;SetTimer(panel,3,10,nullptr);}
        return;
    }
    if(inCallback) return;
    if(shortcuts.recording && id!=Binding && id!=SecondKey) cancelRecording();
    if(id==Search && event==EN_CHANGE && !clearing) refreshRows();
    if(id==Library && event==LBN_SELCHANGE) {
        size_t i=size_t(SendMessageW(ctrl(Library),LB_GETCURSEL,0,0));
        if(keyboardSelection && i<rows.size()) {
            pendingRow=entries[rows[i]].handle;
            if(SetTimer(panel,3,150,nullptr)) {InvalidateRect(ctrl(Library),nullptr,FALSE);return;}
        }
        openRow(i);
    }
    if(event!=BN_CLICKED && !(event==BN_DOUBLECLICKED &&
       (id==Startup || id==Compact || id==ReleaseWeb || id==Resume))) return;
    switch(id) {
    case Close:hide();break;
    case Language:switchLanguage();break;
    case Settings:selectView(View::settings);break;
    case Catalog:selectView(View::library);break;
    case Binding:case SecondKey:record(id);break;
    case RemoveKey:saveKeys({shortcuts.keys.first,0});break;
    case ResetKeys:saveKeys({});break;
    case ResetOpacity:adjustOpacity(workspace::fullOpacity,false);break;
    case Startup:
        if(save(L"StartupHint",!showHint)) showHint=!showHint;
        InvalidateRect(ctrl(Startup),nullptr,FALSE);break;
    case Action:performAction();break;
    case CopyRuntimeLink:
        if(webError.missingSecurityInterface && IsWindowVisible(ctrl(CopyRuntimeLink))) {
            CallbackScope scope;
            SetWindowTextW(ctrl(CopyRuntimeLink),copyRuntimeLink()?tr(L"已复制下载链接",L"Link copied"):tr(L"复制失败，请重试",L"Copy failed. Retry"));
        }
        break;
    case Compact:fold(!compact);break;
    case Fold:fold(!narrow());break;
    case Find:search();break;
    case Clear:SetWindowTextW(ctrl(Search),L"");search();break;
    case ReleaseWeb:
        if(save(L"ReleaseWeb",!releaseWeb)) releaseWeb=!releaseWeb;
        InvalidateRect(ctrl(ReleaseWeb),nullptr,FALSE);break;
    case Resume:
        if(save(L"Resume",!resume)) {resume=!resume;waitingPage.clear();rememberPage();}
        EnableWindow(ctrl(ReleaseWeb),resume);
        InvalidateRect(ctrl(Resume),nullptr,FALSE);break;
    }
}
LRESULT CALLBACK proc(HWND window,UINT msg,WPARAM wp,LPARAM lp) {
    switch(msg) {
    case web::wake:web::pump();return 0;
    case web::dismiss:
        if(!inCallback && web::matches(wp) && IsWindowVisible(panel)) {
            shortcuts.sample();
            hide();
        }
        return 0;
    case WM_NEXTDLGCTL:
        if(lp && HWND(wp)==ctrl(Library)) SetFocus(ctrl(Library));
        return 0;
    case WM_MOVE: {CallbackScope scope;web::moved();break;}
    case dispatchMessage: dispatch(wp);return 0;
    case WM_NCCALCSIZE:return wp?WVR_REDRAW:0;
    case WM_NCLBUTTONDOWN:
        if(overlays::beginResize(int(wp),{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)})) return 0;
        break;
    case WM_MOUSEMOVE:case WM_LBUTTONUP:
        if(overlays::resizing()) {
            POINT at{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
            ClientToScreen(window,&at);overlays::drag(at);
            if(msg==WM_LBUTTONUP) overlays::finishResize(true);
            return 0;
        }
        break;
    case WM_ACTIVATE:
        if(LOWORD(wp)==WA_INACTIVE) {cancelRecording();overlays::finishResize(false);}
        break;
    case WM_CAPTURECHANGED:case WM_CANCELMODE:
        overlays::finishResize(false);break;
    case WM_NCHITTEST: {
        POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(window,&p);
        int x=units(p.x),y=units(p.y);
        if(!IsZoomed(window)) {
            if(y<5) return x<7?HTTOPLEFT:(x>=width-7?HTTOPRIGHT:HTTOP);
            if(y>=height-5) return x<7?HTBOTTOMLEFT:(x>=width-7?HTBOTTOMRIGHT:HTBOTTOM);
            if(x<5) return HTLEFT;if(x>=width-5) return HTRIGHT;
        }
        return y<32 && x<width-48?HTCAPTION:HTCLIENT;
    }
    case WM_GETMINMAXINFO: {
        auto mm=reinterpret_cast<MINMAXINFO*>(lp);
        mm->ptMinTrackSize={MulDiv(workspace::minWidth,dpi,96),MulDiv(workspace::minHeight,dpi,96)};
        return 0;
    }
    case WM_ENTERSIZEMOVE:moving=true;break;
    case WM_EXITSIZEMOVE:moving=false;rememberPlacement();break;
    case WM_SIZE:
        if(panel && wp!=SIZE_MINIMIZED) {
            if(wp==SIZE_RESTORED || wp==SIZE_MAXIMIZED) rememberPlacement();
            layout();
            if(IsWindowVisible(panel))
                RedrawWindow(panel,nullptr,nullptr,RDW_UPDATENOW|RDW_ALLCHILDREN);
        }
        return 0;
    case WM_DPICHANGED: {
        dpi=HIWORD(wp)?HIWORD(wp):compat::windowDpi(window);
        RECT r=*reinterpret_cast<RECT*>(lp);
        changingDpi=true;
        SetWindowPos(window,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_NOACTIVATE);
        changingDpi=false;
        layout();return 0;
    }
    case WM_TIMER:
        if(wp==1) {
            pollKey();overlays::tick(shortcuts);
            if(registrationChanged && !waitingPage.empty() && IsWindowVisible(panel) &&
               !moving && !overlays::resizing() && GetForegroundWindow()==panel) restorePage();
            if(web::tick(releaseWeb,!resume)) {webReady=false;webParked=true;}
            if(webParked && !inCallback && IsWindowVisible(panel) && view==View::plugin) {
                // Recreate from the still-registered descriptor, with a new generation.
                mount();
                updateControls();
            }
        }
        if(wp==3 && pendingRow && !inCallback) {
            auto h=pendingRow;stopPending();selectView(View::plugin,h);
        }
        if(wp==2) animate();
        return 0;
    case WM_WINDOWPOSCHANGED: {
        UINT flags=reinterpret_cast<WINDOWPOS*>(lp)->flags;
        if(flags&(SWP_SHOWWINDOW|SWP_HIDEWINDOW)) {
            CallbackScope scope;web::visible((flags&SWP_SHOWWINDOW)!=0);
        }
        break;
    }
    case WM_SHOWWINDOW:
        {CallbackScope scope;web::visible(wp!=0);}
        overlays::panelVisible(wp!=0);
        if(!wp) cancelRecording();
        if(wp) SetTimer(window,2,33,nullptr);
        else KillTimer(window,2);
        break;
    case WM_CLOSE:if(!inCallback) hide();return 0;
    case WM_DESTROY:overlays::release();publishEndpoint(nullptr);PostQuitMessage(0);return 0;
    case WM_COMMAND:command(LOWORD(wp),HIWORD(wp));return 0;
    case WM_HSCROLL:
        if(lp && (HWND)lp==ctrl(Opacity)) {
            adjustOpacity(int(SendMessageW(ctrl(Opacity),TBM_GETPOS,0,0)),LOWORD(wp)==TB_THUMBTRACK);
        } else if(lp && (HWND)lp==ctrl(Inset)) {
            int value=int(SendMessageW(ctrl(Inset),TBM_GETPOS,0,0))*4;
            if(value!=margin && save(L"Margin",value)) margin=value;
            SendMessageW(ctrl(Inset),TBM_SETPOS,TRUE,margin/4);
        }
        return 0;
    case WM_NOTIFY: {
        auto nm=(NMHDR*)lp;
        if(nm && nm->code==NM_CUSTOMDRAW && (nm->hwndFrom==ctrl(Inset) || nm->hwndFrom==ctrl(Opacity))) {
            HWND slider=nm->hwndFrom;
            auto draw=reinterpret_cast<NMCUSTOMDRAW*>(lp);
            if(draw->dwDrawStage==CDDS_PREPAINT) {
                RECT bar{},thumb{};
                SendMessageW(slider,TBM_GETCHANNELRECT,0,(LPARAM)&bar);
                SendMessageW(slider,TBM_GETTHUMBRECT,0,(LPARAM)&thumb);
                DRAWITEMSTRUCT item{};
                item.hDC=draw->hdc;
                GetClientRect(slider,&item.rcItem);
                Canvas c;
                if(beginItem(item,1,c)) {
                    c.target->Clear(ColorF(paper));
                    float x=(thumb.left+thumb.right)*.5f,y=item.rcItem.bottom*.5f;
                    c.stroke(float(bar.left),y,float(bar.right),y,line,scale*4);
                    c.stroke(float(bar.left),y,x,y,blue,scale*4);
                    c.dot(x,y,scale*5.5f,blue);
                    if(GetFocus()==slider) c.circle(x,y,scale*7,blue);
                    endItem();return CDRF_SKIPDEFAULT;
                }
            }
        }
        if(nm && nm->hwndFrom==tip && nm->code==TTN_GETDISPINFOW && size_t(hovered)<rows.size()) {
            auto& p=plugins.at(entries[rows[hovered]].handle);
            tipText=p.title()+L"\n"+std::wstring(p.id.begin(),p.id.end());
            if(p.open) tipText+=tr(L"　↗ 独立窗口",L"  ↗ Separate window");
            reinterpret_cast<NMTTDISPINFOW*>(lp)->lpszText=tipText.data();
            return 0;
        }
        break;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
        if((HWND)lp==ctrl(Search) || (HWND)lp==ctrl(Library) || (HWND)lp==ctrl(Inset) || (HWND)lp==ctrl(Opacity)) {
            SetTextColor((HDC)wp,RGB(11,19,33));SetBkColor((HDC)wp,RGB(246,248,253));
            return (LRESULT)railBrush;
        }
        break;
    case WM_DRAWITEM: {CallbackScope scope;drawItem(*reinterpret_cast<DRAWITEMSTRUCT*>(lp));return TRUE;}
    case WM_ERASEBKGND:return TRUE;
    case WM_PAINT: {
        PAINTSTRUCT ps{};HDC dc=BeginPaint(window,&ps);
        Canvas c;
        if(beginFrame(window,dc,scale,c)) {paint(c);endFrame(window);}
        EndPaint(window,&ps);return 0;
    }
    }
    return DefWindowProcW(window,msg,wp,lp);
}
BOOL CALLBACK findGame(HWND w,LPARAM) {
    DWORD pid{};GetWindowThreadProcessId(w,&pid);
    if(pid!=GetCurrentProcessId() || GetWindow(w,GW_OWNER) || !IsWindowVisible(w)) return TRUE;
    wchar_t title[256]{};GetWindowTextW(w,title,256);
    if(!wcsstr(title,L"MONSTER HUNTER: WORLD")) return TRUE;
    game=w;return FALSE;
}
void initialize() {
    const auto awareness=compat::initThreadDpi();
    while(!game) {EnumWindows(findGame,0);if(!game) Sleep(300);}
    dpi=compat::windowDpi(game);
    log(compat::systemVersion()+L"; DPI thread="+awareness+L"; initial DPI="+std::to_wstring(dpi));

    INITCOMMONCONTROLSEX cc{sizeof(cc),ICC_BAR_CLASSES|ICC_WIN95_CLASSES};
    InitCommonControlsEx(&cc);
    if(!skin::init()) throw std::runtime_error("Direct2D / DirectWrite initialization");
    scale=dpi/96.f;
    railBrush=CreateSolidBrush(RGB(246,248,253));
    WNDCLASSW cls{};cls.lpfnWndProc=proc;cls.hInstance=instance;cls.hCursor=LoadCursor(nullptr,IDC_ARROW);
    cls.lpszClassName=L"WorldPluginHub.Panel.v1";
    if(!RegisterClassW(&cls)) throw std::runtime_error("window class");
    RECT g{};GetWindowRect(game,&g);
    panel=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_CONTROLPARENT,cls.lpszClassName,L"World Plugin Hub",
        WS_POPUP|WS_THICKFRAME|WS_MAXIMIZEBOX|WS_CLIPCHILDREN,g.left,g.top,
        std::min(px(workspace::defaultWidth),int(g.right-g.left)),std::min(px(workspace::defaultHeight),int(g.bottom-g.top)),
        game,nullptr,instance,nullptr);
    if(!panel) throw std::runtime_error("panel window");
    child(Search,L"EDIT",L"",ES_AUTOHSCROLL);
    SetWindowSubclass(ctrl(Search),editProc,2,0);
    SendMessageW(ctrl(Search),EM_SETLIMITTEXT,128,0);
    child(Library,L"LISTBOX",L"",LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|WS_VSCROLL);
    SetWindowSubclass(ctrl(Library),listProc,1,0);
    child(Language,L"BUTTON",L"",BS_OWNERDRAW);
    SetWindowSubclass(ctrl(Language),languageProc,1,0);
    tooltip(ctrl(Library));
    child(Settings,L"BUTTON",L"",BS_OWNERDRAW);
    child(Close,L"BUTTON",L"",BS_OWNERDRAW);
    child(Action,L"BUTTON",L"",BS_OWNERDRAW);
    child(CopyRuntimeLink,L"BUTTON",L"",BS_OWNERDRAW);
    child(Binding,L"BUTTON",L"",BS_OWNERDRAW);
    child(SecondKey,L"BUTTON",L"",BS_OWNERDRAW);
    child(RemoveKey,L"BUTTON",L"",BS_OWNERDRAW);
    child(ResetKeys,L"BUTTON",L"",BS_OWNERDRAW);
    child(Startup,L"BUTTON",L"",BS_OWNERDRAW);
    child(Catalog,L"BUTTON",L"",BS_OWNERDRAW);
    child(Fold,L"BUTTON",L"",BS_OWNERDRAW);
    child(Find,L"BUTTON",L"",BS_OWNERDRAW);
    child(Clear,L"BUTTON",L"",BS_OWNERDRAW);
    child(Resume,L"BUTTON",L"",BS_OWNERDRAW);
    child(Compact,L"BUTTON",L"",BS_OWNERDRAW);
    child(ReleaseWeb,L"BUTTON",L"",BS_OWNERDRAW);
    releaseWeb=GetPrivateProfileIntW(L"Hub",L"ReleaseWeb",0,settingsPath.c_str())!=0;
    child(Inset,TRACKBAR_CLASSW,L"",TBS_HORZ|TBS_NOTICKS|TBS_BOTH);
    child(Opacity,TRACKBAR_CLASSW,L"",TBS_HORZ|TBS_NOTICKS|TBS_BOTH);
    child(ResetOpacity,L"BUTTON",L"",BS_OWNERDRAW);
    SendMessageW(ctrl(Opacity),TBM_SETRANGE,FALSE,MAKELONG(workspace::minOpacity,workspace::fullOpacity));
    SendMessageW(ctrl(Opacity),TBM_SETPAGESIZE,0,5);
    if(!setPanelOpacity(workspace::readOpacity(settingsPath.c_str())))
        log(L"Could not restore opacity. Using opaque panel.");
    savedOpacity=opacity;
    SendMessageW(ctrl(Opacity),TBM_SETPOS,TRUE,opacity);
    resume=GetPrivateProfileIntW(L"Hub",L"Resume",1,settingsPath.c_str())!=0;
    placement=workspace::Placement::read(settingsPath.c_str());
    if(resume) waitingPage=workspace::readPage(settingsPath.c_str());
    compact=GetPrivateProfileIntW(L"Hub",L"Compact",0,settingsPath.c_str())!=0;
    margin=std::clamp(int(GetPrivateProfileIntW(L"Hub",L"Margin",0,settingsPath.c_str())),0,32)/4*4;
    SendMessageW(ctrl(Inset),TBM_SETRANGE,FALSE,MAKELONG(0,8));
    SendMessageW(ctrl(Inset),TBM_SETPOS,TRUE,margin/4);
    wchar_t lang[16]{};
    GetPrivateProfileStringW(L"Hub",L"Language",L"zh",lang,16,settingsPath.c_str());
    language.store(!_wcsicmp(lang,L"en")?WPH_LANG_EN:WPH_LANG_ZH);
    shortcuts.load(settingsPath);
    translateControls();
    showHint=GetPrivateProfileIntW(L"Hub",L"StartupHint",1,settingsPath.c_str())!=0;
    overlays::initialize(showHint);
    updateControls();
    if(!SetTimer(panel,1,25,nullptr)) throw std::runtime_error("hotkey timer");
    publishEndpoint(panel);log(std::wstring(L"Ready; ABI 1; hotkey ")+shortcuts.text()+L"; " WPH_RELEASE_W);
}
}
void notifyLanguage(WphHandle handle,const Plugin& p) noexcept {
    if(!p.locale.callback) return;
    CallbackScope scope;
    try {p.locale.callback(handle,language.load(),active==handle?page:nullptr,p.context);}
    catch(...) {try {log(L"Language callback failed: "+p.name);} catch(...) {}}
}
void prepareIndex(WphHandle omit) {buildIndex(omit);}
void changed(WphHandle removed) noexcept {
    // The only throwing index work ran before commit. No window call is
    // allowed while active or the list still refers to a removed handle.
    if(!removed && !waitingPage.empty()) registrationChanged=true;
    if(removed==lastVisited) lastVisited=0;
    bool returnHome=removed && removed==active;
    if(returnHome) {active=0;view=View::library;failed=false;notice.clear();}
    try {
        if(returnHome) clearPage();
        if(returnHome || plugins.empty()) resetSearch();
        refreshRows(false);
        updateControls();
    } catch(...) {
        rows.clear();hovered=-1;
        SendMessageW(ctrl(Library),LB_RESETCONTENT,0,0);
        SendMessageW(ctrl(Library),WM_SETREDRAW,TRUE,0);
        visible(Library,false);
        InvalidateRect(panel,nullptr,FALSE);
    }
}
void webStatus(WebFailure error) {
    webReady=!error;failed=bool(error);webError=error;
    visible(Action,failed);
    if(failed) SetWindowTextW(ctrl(Action),tr(L"重新打开",L"Try again"));
    if(error.missingSecurityInterface) SetWindowTextW(ctrl(CopyRuntimeLink),tr(L"复制微软下载链接",L"Copy Microsoft link"));
    visible(CopyRuntimeLink,error.missingSecurityInterface);
    InvalidateRect(panel,nullptr,FALSE);
}
bool toggleKey(int vk){return shortcuts.keys.has(vk) && Shortcuts::plain(false);}
void log(const std::wstring& message) {
    if(dataDir.empty()) return;
    std::ofstream stream(dataDir/L"runtime.log",std::ios::app);
    int count=WideCharToMultiByte(CP_UTF8,0,message.data(),int(message.size()),nullptr,0,nullptr,nullptr);
    std::string utf8(count,'\0');
    WideCharToMultiByte(CP_UTF8,0,message.data(),int(message.size()),utf8.data(),count,nullptr,nullptr);
    SYSTEMTIME t{};GetLocalTime(&t);
    stream<<t.wYear<<'-'<<t.wMonth<<'-'<<t.wDay<<' '<<t.wHour<<':'<<t.wMinute<<':'<<t.wSecond
          <<" ["<<GetCurrentProcessId()<<"] "<<utf8<<'\n';
}
DWORD WINAPI run(void*) {
    bool comReady=false;
    try {
        wchar_t path[32768]{};
        if(!GetModuleFileNameW(nullptr,path,32768) ||
           _wcsicmp(fs::path(path).filename().c_str(),L"MonsterHunterWorld.exe")) return 0;
        if(!GetModuleFileNameW(instance,path,32768)) return 0;
        dataDir=fs::path(path).parent_path()/L"WorldPluginHub";
        std::error_code ec;fs::create_directories(dataDir,ec);
        settingsPath=dataDir/L"settings.ini";
        if(FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED))) throw std::runtime_error("COM");
        comReady=true;
        initialize();
        MSG msg{};
        while(GetMessageW(&msg,nullptr,0,0)>0) {
            if(IsWindowVisible(panel) && (msg.hwnd==panel || IsChild(panel,msg.hwnd))) {
                bool key=msg.message==WM_KEYDOWN || msg.message==WM_SYSKEYDOWN;
                if(key && overlays::resizing()) {
                    if(msg.wParam==VK_ESCAPE) overlays::finishResize(false);
                    continue;
                }
                if(key && shortcuts.recording) {
                    if(!(msg.lParam&(1L<<30))) acceptKey(int(msg.wParam));
                    continue;
                }
                if(key && msg.wParam==VK_ESCAPE) {hide();continue;}
                if(key && usable(int(msg.wParam),msg.hwnd) && Shortcuts::plain(false)) {
                    if(!(msg.lParam&(1L<<30))) {shortcuts.sample();hide();}
                    continue;
                }

                if(key && msg.hwnd==ctrl(Search) &&
                    (msg.wParam==VK_RETURN || msg.wParam==VK_DOWN) && !rows.empty()) {
                    if(msg.wParam==VK_RETURN) openRow(0);
                    else {SetFocus(ctrl(Library));SendMessageW(ctrl(Library),LB_SETCURSEL,0,0);}
                    continue;
                }
                if(key && msg.hwnd==ctrl(Library) && msg.wParam==VK_RETURN && !rows.empty()) {
                    auto row=SendMessageW(ctrl(Library),LB_GETCURSEL,0,0);
                    openRow(row==LB_ERR?0:size_t(row));continue;
                }
                if(key && home() && msg.wParam==VK_OEM_2 && msg.hwnd!=ctrl(Search)) {
                    search();continue;
                }
                if(IsDialogMessageW(panel,&msg)) continue;
            }
            TranslateMessage(&msg);DispatchMessageW(&msg);
        }
    } catch(const std::exception& ex) {
        std::string error=ex.what();
        log(L"Hub initialization failed: "+std::wstring(error.begin(),error.end()));
    } catch(...) {log(L"Hub initialization failed");}
    publishEndpoint(nullptr);overlays::release();web::release();skin::release();
    if(comReady) CoUninitialize();
    if(bodyFont) DeleteObject(bodyFont);
    if(railBrush) DeleteObject(railBrush);
    return 0;
}
}
