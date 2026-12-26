// An isolated Win32 game-window stand-in for ABI and page lifetime tests.
#include "../sdk/WorldPluginHub.h"
#include "../sdk/WorldPluginHubWeb.h"
#include "../sdk/WorldPluginHubLanguage.h"
#include "../src/workspace.h"
#include <atomic>
#include <filesystem>
#include <iostream>
extern "C" WphResult WINAPI WebStart(HINSTANCE);
extern "C" WphResult WINAPI WebStop();
#include <stdexcept>
#include <string>
#include <cstring>
#include <array>
#include <thread>
#include <commctrl.h>
#include <fstream>
#include <tlhelp32.h>

extern "C" WphResult WINAPI ControlsStart(HINSTANCE);
extern "C" WphResult WINAPI ControlsStop();

namespace {
HWND game{},panel{};
bool preview=false;
HWND standalone{};
int opens=0, attempts=0;
const WphApiV1* api{};
WphHandle launchHandle{};
WphResult reentrant=-1;
void check(bool ok,const char* label) {
    if(!ok) throw std::runtime_error(label);
    std::cout<<"PASS "<<label<<std::endl;
}
BOOL WINAPI launch(HWND owner,void* context) {
    if(owner!=game || context!=&opens) return FALSE;
    ++opens;reentrant=api->unregister_plugin(launchHandle);
    if(opens==1) return FALSE;
    standalone=CreateWindowExW(WS_EX_TOOLWINDOW,L"Static",L"Standalone test panel",WS_OVERLAPPEDWINDOW|WS_VISIBLE,
        130,130,320,200,owner,nullptr,GetModuleHandleW(nullptr),nullptr);
    return standalone!=nullptr;
}
HWND WINAPI failOnce(HWND parent,void*) {
    if(!attempts++) return nullptr;
    return CreateWindowW(L"STATIC",L"retry worked",WS_CHILD,0,0,1,1,parent,nullptr,nullptr,nullptr);
}
template<class T> T symbol(HMODULE module,const char* name) {
    auto addr=GetProcAddress(module,name);
    if(!addr) throw std::runtime_error(name);
    T func;memcpy(&func,&addr,sizeof(func));return func;
}
void click(int id) {SendDlgItemMessageW(panel,id,BM_CLICK,0,0);}
void select(const wchar_t* title) {
    HWND list=GetDlgItem(panel,111);
    int row=(int)SendMessageW(list,LB_FINDSTRINGEXACT,WPARAM(-1),(LPARAM)title);
    if(row<0) throw std::runtime_error("list entry missing");
    SendMessageW(list,LB_SETCURSEL,row,0);
    SendMessageW(panel,WM_COMMAND,MAKEWPARAM(111,LBN_SELCHANGE),(LPARAM)list);
}
HWND findPage() {
    HWND host=FindWindowExW(panel,nullptr,L"Static",nullptr);
    return FindWindowExW(host,nullptr,L"Wph.Example.Page.v1",nullptr);
}
#include "integration.h"
#include "restart.h"
#include "language.h"
#include "opacity.h"
#include "compatibility.h"
DWORD WINAPI test(void*) {
    try {
        if(mode==L"--dpi-missing") simulate(L"no-dpi");
        if(mode==L"--dpi-v1") simulate(L"PMv2");
        auto example=LoadLibraryW(L"Example.dll");
        if(!example) throw std::runtime_error("missing Example.dll");
        auto start=symbol<WphResult(WINAPI*)(HINSTANCE)>(example,"ExampleTryRegister");
        auto stop=symbol<WphResult(WINAPI*)()>(example,"ExampleStop");
        check(start(example)==WPH_NOT_READY,"plugin starts before Hub");
        auto dll=LoadLibraryW(L"WorldPluginHub.dll");
        if(!dll) throw std::runtime_error("missing Hub DLL");
        auto get=symbol<WphGetApi>(dll,"WorldPluginHub_GetApi");
        check(get(2)==nullptr,"unknown ABI rejected");
        api=WphFindApiV1();check(api!=nullptr,"C ABI v1 negotiated");
        WphResult result=WPH_NOT_READY;
        for(int i=0;i<140 && result==WPH_NOT_READY;i++) {result=start(example);Sleep(30);}
        check(result==WPH_OK,"delayed registration succeeds");
        for(HWND w=GetTopWindow(nullptr);w;w=GetWindow(w,GW_HWNDNEXT)) {
            wchar_t cls[128]{};GetClassNameW(w,cls,128);
            if(GetWindow(w,GW_OWNER)==game && !wcscmp(cls,L"WorldPluginHub.Panel.v1")) {panel=w;break;}
        }
        check(panel!=nullptr,"Hub owned by test window");
        check(ControlsStart(GetModuleHandleW(nullptr))==WPH_OK,"optional SDK form registers");
        if(mode.starts_with(L"--language")) {
            languageTest(dll);PostMessageW(game,WM_APP,0,0);return 0;
        }
        if(mode.starts_with(L"--dpi-") || mode==L"--compat" || mode==L"--optional" || mode==L"--release") {
            compatibilityTest();PostMessageW(game,WM_APP,0,0);return 0;
        }
        if(mode.starts_with(L"--opacity")) {
            opacityTest();PostMessageW(game,WM_APP,0,0);return 0;
        }
        if(mode.starts_with(L"--restart-")) {
            restartTest(stop);PostMessageW(game,WM_APP,0,0);return 0;
        }
        if(!mode.empty() && !preview) {
            integration();PostMessageW(game,WM_APP,0,0);return 0;
        }
        if(preview) {
            WphPluginV1 sample{};
            sample.size=sizeof(sample);
            sample.version=L"1.0";
            sample.create_page=failOnce;
            const wchar_t* names[]={L"环境时钟",L"采集记录",L"任务备忘",L"界面调节",L"远征计时"};
            const char* ids[]={"field.clock","gather.log","field.notes","hud.layout","expedition.timer"};
            for(int i=0;i<5;i++) {
                if(i==2) continue;
                sample.id=ids[i];sample.name=names[i];
                if(i==4) {sample.create_page=nullptr;sample.open_window=launch;}
                WphHandle token{};
                check(api->register_plugin(&sample,&token)==WPH_OK,"preview row");
            }
            ShowWindowAsync(panel,SW_SHOW);
            Sleep(45000);
            PostMessageW(game,WM_APP,0,0);
            return 0;
        }
        WphPluginV1 p{};p.size=sizeof(p);p.id="example.hub-page";p.name=L"窗口入口";p.open_window=launch;p.context=&opens;
        check(api->register_plugin(&p,&launchHandle)==WPH_DUPLICATE_ID && !launchHandle,"duplicate ID rejected");
        p.id="example.window";p.size--;
        check(api->register_plugin(&p,&launchHandle)==WPH_INVALID,"short descriptor rejected");p.size++;
        p.create_page=failOnce;
        check(api->register_plugin(&p,&launchHandle)==WPH_INVALID,"ambiguous entry rejected");p.create_page=nullptr;
        check(api->register_plugin(&p,&launchHandle)==WPH_OK,"standalone window registered");
        p.id="example.retry";p.name=L"重试样例";p.open_window=nullptr;p.create_page=failOnce;
        WphHandle retry{};
        check(api->register_plugin(&p,&retry)==WPH_OK,"second embedded plugin registered");
        WphPluginV1 concurrent=p;concurrent.id="example.concurrent";
        std::array<WphHandle,6> handles{};
        std::array<WphResult,6> results{};
        std::array<std::thread,6> workers;
        for(size_t i=0;i<workers.size();i++) workers[i]=std::thread([&,i]{
            results[i]=api->register_plugin(&concurrent,&handles[i]);
        });
        for(auto& worker:workers) worker.join();
        size_t winners=0;
        for(size_t i=0;i<workers.size();i++) {
            if(results[i]==WPH_OK && handles[i]) {
                ++winners;
                if(api->unregister_plugin(handles[i])!=WPH_OK) throw std::runtime_error("concurrent cleanup");
            } else if(results[i]!=WPH_DUPLICATE_ID || handles[i]) throw std::runtime_error("concurrent result");
        }
        check(winners==1,"six concurrent registrations yield one owner");
        ShowWindowAsync(panel,SW_SHOW);Sleep(100);
        select(L"接入示例");HWND page=findPage();check(page!=nullptr,"SDK DLL embedded a real child window");
        RECT r{};GetClientRect(page,&r);check(r.right>100 && r.bottom>100,"child fills content region");
        SendDlgItemMessageW(page,1,BM_CLICK,0,0);
        check(SendDlgItemMessageW(page,1,BM_GETCHECK,0,0)==BST_CHECKED,"hosted control receives input");
        RECT expanded=r;
        click(118);
        GetClientRect(page,&r);
        check(r.right>expanded.right && IsWindow(page),"compact rail gives space without remounting");
        check(SendDlgItemMessageW(page,1,BM_GETCHECK,0,0)==BST_CHECKED,"compact toggle keeps input state");
        click(119);
        check(IsWindowVisible(GetDlgItem(panel,110)),"compact search expands");
        SetWindowTextW(GetDlgItem(panel,110),L"example window");
        check(SendDlgItemMessageW(panel,111,LB_GETCOUNT,0,0)==1,"search by displayed words");
        click(120);
        click(118);
        click(118);
        check(IsWindowVisible(GetDlgItem(panel,110)) && IsWindow(page),"full rail restored");
        select(L"通知设置");
        HWND area=FindWindowExW(panel,nullptr,L"Static",nullptr);
        HWND form=FindWindowExW(area,nullptr,L"WorldPluginHub.Example.Controls.v1",nullptr);
        check(form!=nullptr,"optional SDK form mounted");
        SendDlgItemMessageW(form,1,BM_CLICK,0,0);
        HWND slider=GetDlgItem(form,2);
        SendMessageW(slider,TBM_SETPOS,TRUE,11);
        SendMessageW(form,WM_HSCROLL,TB_THUMBPOSITION,(LPARAM)slider);
        click(112);
        select(L"通知设置");
        area=FindWindowExW(panel,nullptr,L"Static",nullptr);
        form=FindWindowExW(area,nullptr,L"WorldPluginHub.Example.Controls.v1",nullptr);
        check(form && SendDlgItemMessageW(form,1,BM_GETCHECK,0,0)==BST_CHECKED &&
            SendDlgItemMessageW(form,2,TBM_GETPOS,0,0)==11,"form retains toggle and slider values");
        check(ControlsStop()==WPH_OK && !IsWindow(form),"form releases active page");
        select(L"接入示例");page=findPage();
        click(112);check(!IsWindow(page),"page destroyed on navigation");
        select(L"接入示例");page=findPage();
        check(page && SendDlgItemMessageW(page,1,BM_GETCHECK,0,0)==BST_CHECKED,"plugin state survives remount");
        SetWindowTextW(GetDlgItem(panel,110),L"EXAMPLE.WINDOW");
        check(SendDlgItemMessageW(panel,111,LB_GETCOUNT,0,0)==1,"case-insensitive ID search");
        SetWindowTextW(GetDlgItem(panel,110),L"missing");
        check(!IsWindowVisible(GetDlgItem(panel,111)),"empty search state");
        SetWindowTextW(GetDlgItem(panel,110),L"");
        select(L"重试样例");check(IsWindowVisible(GetDlgItem(panel,114)),"failed create exposes retry");
        click(114);check(attempts==2 && !IsWindowVisible(GetDlgItem(panel,114)),"failed embedded page recovers");
        select(L"窗口入口");click(114);
        check(opens==1 && IsWindowVisible(panel),"declined window request restores Hub");
        check(reentrant==WPH_BUSY,"callback reentry rejected");
        click(114);check(opens==2 && !IsWindowVisible(panel) && IsWindowVisible(standalone) &&
            GetWindow(standalone,GW_OWNER)==game,"standalone window opens and Hub hides");
        SendMessageW(standalone,WM_CLOSE,0,0);
        ShowWindowAsync(panel,SW_SHOW);Sleep(100);select(L"接入示例");page=findPage();
        check(page && stop()==WPH_OK && !IsWindow(page),"active unregister destroys page synchronously");
        check(FreeLibrary(example)!=FALSE,"client DLL unloads after unregister");
        check(api->unregister_plugin(retry)==WPH_OK && api->unregister_plugin(launchHandle)==WPH_OK,"all entries removed");
        check(api->unregister_plugin(launchHandle)==WPH_NOT_FOUND,"stale handle rejected");
        check(SendDlgItemMessageW(panel,111,LB_GETCOUNT,0,0)==0,"registry empty");
        std::array<WphHandle,50> many{};
        p.name=L"重复名称与长名称的兼容性验证 / Long Plugin Name";
        for(size_t i=0;i<many.size();i++) {
            auto name="test.search."+std::to_string(i);
            p.id=name.c_str();
            if(api->register_plugin(&p,&many[i])!=WPH_OK) throw std::runtime_error("large list registration");
        }
        check(SendDlgItemMessageW(panel,111,LB_GETCOUNT,0,0)==50,"fifty identical long names");
        SetWindowTextW(GetDlgItem(panel,110),L"test.search.49");
        check(SendDlgItemMessageW(panel,111,LB_GETCOUNT,0,0)==1,"large list ID search");
        for(auto handle:many) if(api->unregister_plugin(handle)!=WPH_OK) throw std::runtime_error("large list release");
        check(SendDlgItemMessageW(panel,111,LB_GETCOUNT,0,0)==0,"large list cleared");
        for(int n=0;n<12;n++) {
            WphHandle other{};
            p.id="a.other";p.name=L"临时入口";
            if(api->register_plugin(&p,&other)!=WPH_OK || ControlsStart(GetModuleHandleW(nullptr))!=WPH_OK)
                throw std::runtime_error("pair registration");
            select(L"通知设置");
            if(ControlsStop()!=WPH_OK || api->unregister_plugin(other)!=WPH_OK)
                throw std::runtime_error("consecutive release");
            SendMessageW(panel,WM_NULL,0,0);
        }
        check(IsWindowVisible(panel) && SendDlgItemMessageW(panel,111,LB_GETCOUNT,0,0)==0,
              "twelve active-last-row and consecutive unregister cycles");
        PostMessageW(game,WM_APP,0,0);
    } catch(const std::exception& e) {
        std::cerr<<"FAIL "<<e.what()<<std::endl;PostMessageW(game,WM_APP,1,0);
    }
    return 0;
}
LRESULT CALLBACK proc(HWND w,UINT m,WPARAM wp,LPARAM lp) {
    if(m==WM_APP) {PostQuitMessage((int)wp);return 0;}
    return DefWindowProcW(w,m,wp,lp);
}
}
int wmain(int argc,wchar_t** argv) {
    if(argc==2) mode=argv[1];
    preview=argc==2 && !wcscmp(argv[1],L"--preview");
    auto inst=GetModuleHandleW(nullptr);
    WNDCLASSW wc{};wc.lpfnWndProc=proc;wc.hInstance=inst;wc.lpszClassName=L"Wph.Isolated.Host";
    RegisterClassW(&wc);
    game=CreateWindowW(wc.lpszClassName,L"MONSTER HUNTER: WORLD (ABI test)",WS_OVERLAPPEDWINDOW|WS_VISIBLE,
        100,100,1024,720,nullptr,nullptr,inst,nullptr);
    if(!game) return 2;
    CloseHandle(CreateThread(nullptr,0,test,nullptr,0,nullptr));
    MSG msg{};while(GetMessageW(&msg,nullptr,0,0)>0) {TranslateMessage(&msg);DispatchMessageW(&msg);}
    return (int)msg.wParam;
}
