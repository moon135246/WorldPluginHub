// Included by host.cpp, inside its anonymous namespace.
std::wstring mode;
std::atomic<unsigned> reports{},bad{},pongs{};
std::atomic<uint64_t> generation{};
std::atomic<int> response{},reentry{};
std::string previous;
void WINAPI onWeb(WphHandle h,uint64_t g,const char* name,const char* text,void*) {
    auto web=WphFindWebApiV1();
    if(!strcmp(name,"pong") && !strcmp(text,"7") && g==generation) {++pongs;return;}
    if(!strcmp(name,"ready") && !strcmp(text,"云海 ☁ 100%")) {
        generation=g;
        reentry=web->unregister_plugin(h);
        response=web->post(h,g,"state",(std::string(text)+"|"+previous).c_str());
    } else if(!strcmp(name,"result") && !strncmp(text,"4|https://wph-",14) &&
              previous!=text+2 && generation==g) {
        previous=text+2;
        ++reports;
    } else ++bad;
}
template<class F> bool until(F fn,int timeout=9000) {
    auto end=GetTickCount64()+timeout;
    while(GetTickCount64()<end) {if(fn()) return true;Sleep(20);}
    return false;
}
void lifetime() {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    auto m=LoadLibraryW(L"Lifetime.dll");
    auto start=symbol<WphResult(WINAPI*)(HINSTANCE)>(m,"Start");
    auto stop=symbol<WphResult(WINAPI*)()>(m,"Stop");
    auto result=symbol<int(WINAPI*)()>(m,"NestedResult");
    auto scale=symbol<void(WINAPI*)(HWND)>(m,"Scale");
    check(start(m)==WPH_OK,"loadable form registers");
    select(L"长表单");
    auto page=FindWindowExW(FindWindowExW(panel,nullptr,L"Static",nullptr),nullptr,L"Wph.Lifetime",nullptr);
    check(page && GetDlgItem(page,1024),"1024 controls mounted");
    SendDlgItemMessageW(page,1,BM_CLICK,0,0);
    check(result()==WPH_BUSY && IsWindow(page),"nested message pump blocks worker unregister during changed()");
    POINT old{};GetCursorPos(&old);
    SCROLLBARINFO bar{sizeof(bar)};
    SCROLLINFO range{sizeof(range),SIF_ALL};
    check(GetScrollBarInfo(page,OBJID_VSCROLL,&bar) && GetScrollInfo(page,SB_VERT,&range)
        && range.nMax==82979,"150 percent fixture scroll extent exceeds 16 bits");
    int x=(bar.rcScrollBar.left+bar.rcScrollBar.right)/2;
    SetForegroundWindow(panel);Sleep(140);
    SetCursorPos(x,bar.rcScrollBar.top+(bar.xyThumbTop+bar.xyThumbBottom)/2);
    Sleep(100);
    if(GetForegroundWindow()!=panel || WindowFromPoint(POINT{x,bar.rcScrollBar.top+(bar.xyThumbTop+bar.xyThumbBottom)/2})!=page)
        throw std::runtime_error("test scrollbar not foreground");
    std::cout<<"bar "<<bar.rcScrollBar.top<<".."<<bar.rcScrollBar.bottom<<" thumb "<<bar.xyThumbTop<<".."<<bar.xyThumbBottom<<" x "<<x
        <<" hit "<<SendMessageW(page,WM_NCHITTEST,0,MAKELPARAM(x,bar.rcScrollBar.top+(bar.xyThumbTop+bar.xyThumbBottom)/2))<<std::endl;
    mouse_event(MOUSEEVENTF_LEFTDOWN,0,0,0,0);Sleep(100);
    GUITHREADINFO info{sizeof(info)};
    GetGUIThreadInfo(GetWindowThreadProcessId(page,nullptr),&info);
    std::cout<<"capture="<<(info.hwndCapture==page)<<std::endl;
    for(int i=1;i<=8;i++) {
        SetCursorPos(x,bar.rcScrollBar.top+bar.xyThumbBottom+(bar.rcScrollBar.bottom-bar.rcScrollBar.top-bar.xyThumbBottom-bar.dxyLineButton-1)*i/8);
        Sleep(90);GetScrollInfo(page,SB_VERT,&range);
        std::cout<<" track="<<range.nTrackPos<<" pos="<<range.nPos<<std::endl;
    }
    Sleep(300);
    int tracking=GetScrollPos(page,SB_VERT);
    mouse_event(MOUSEEVENTF_LEFTUP,0,0,0,0);Sleep(200);SetCursorPos(old.x,old.y);
    std::cout<<"scroll tracking="<<tracking<<" released="<<GetScrollPos(page,SB_VERT)<<std::endl;
    check(tracking>65535 && tracking==range.nMax-int(range.nPage)+1,"real thumb drag reaches final row");
    check(GetScrollPos(page,SB_VERT)==tracking,"release retains full track position");
    LOGFONTW before{},after{};
    GetObjectW((HFONT)SendDlgItemMessageW(page,1,WM_GETFONT,0,0),sizeof(before),&before);
    scale(page);
    GetObjectW((HFONT)SendDlgItemMessageW(page,1024,WM_GETFONT,0,0),sizeof(after),&after);
    check(before.lfHeight==-23 && after.lfHeight==-30 && GetScrollPos(page,SB_VERT)>100000,
        "simulated 150 to 200 percent updates child fonts and scroll");
    check(stop()==WPH_OK && !IsWindow(page) && FreeLibrary(m),"worker retries after callback and unloads DLL");
}
void webTests() {
    auto web=WphFindWebApiV1();
    check(web && !symbol<WphGetWebApi>(GetModuleHandleW(L"WorldPluginHub.dll"),"WorldPluginHub_GetWebApi")(99),
        "independent web ABI and unknown version");
    auto root=std::filesystem::current_path()/L"audit";
    WphWebPageV1 d{sizeof(d),1,"audit.web",L"审查",L"1",root.c_str(),1,onWeb,nullptr};
    WphHandle h{};
    auto add=[&]{return web->register_page(&d,&h);};
    d.size--;check(add()==WPH_INVALID && !h,"short web descriptor");d.size++;
    d.abi++;check(add()==WPH_INVALID,"invalid web ABI");d.abi--;
    d.permissions=2;check(add()==WPH_INVALID,"unknown permission");d.permissions=1;
    d.root=L"..\\invalid";check(add()==WPH_INVALID,"relative web root");d.root=root.c_str();
    d.id="example.hub-page";check(add()==WPH_DUPLICATE_ID,"shared ID namespace");d.id="audit.web";
    check(add()==WPH_OK && h,"web page registered");
    auto retry=[] {return IsWindowVisible(GetDlgItem(panel,114));};
    if(mode==L"--no-runtime" || mode==L"--unsafe") {
        select(L"审查");
        check(until(retry),"web failure presents retry");
        if(mode==L"--unsafe") {
            auto link=root/L"linked.json";
            check(std::filesystem::equivalent(link,root/L"private.txt") &&
                  std::filesystem::hard_link_count(link)==2,"specific hardlink fixture confirmed");
            std::filesystem::remove(link);
        }
        click(114);
        if(mode==L"--unsafe") check(until([]{return reports==1;}),"fix unsafe resource and retry");
        else check(until(retry),"unavailable runtime retry stays local");
        select(L"接入示例");
        check(findPage()!=nullptr && !retry(),"native page survives web failure");
        return;
    }
    select(L"审查");
    auto old=h;
    check(web->unregister_plugin(h)==WPH_OK && add()==WPH_OK && h!=old,"unregister loading page and reuse ID");
    auto start=GetTickCount64();
    select(L"审查");
    check(until([]{return reports==1;},20000),"JS to plugin to JS Unicode round trip and origin checks");
    std::cout<<"first web roundtrip including 80 ms JS timer: "<<GetTickCount64()-start<<" ms"<<std::endl;
    check(response==WPH_OK && reentry==WPH_BUSY && !bad,"malformed, non-string, oversize and nested unregister rejected");
    auto first=generation.load();
    if(mode==L"--idle") {
        click(113);
        Sleep(3200);
        check(!IsWindowVisible(panel) && web->post(h,first,"probe","7")==WPH_OK,"reply accepted during sleep");
        Sleep(800);
        check(!pongs,"queued reply did not wake script");
        ShowWindowAsync(panel,SW_SHOW);
        check(until([]{return pongs==1;}) && reports==1 && generation==first,"reply delivered once on resume");
        for(int i=0;i<3;i++) {
            click(113);
            Sleep(1460+i*40);
            ShowWindowAsync(panel,SW_SHOW);
            Sleep(250);
            check(web->post(h,first,"probe","7")==WPH_OK && until([i]{return pongs==unsigned(i+2);}),
                  "rapid show at suspension boundary");
        }
        click(113);
        Sleep(2000);
        check(web->post(h,first,"probe","7")==WPH_OK && web->unregister_plugin(h)==WPH_OK,
              "unregister while suspended with pending reply");
        check(web->post(h,first,"probe","7")==WPH_NOT_FOUND && add()==WPH_OK,"generation invalidated on unregister");
        ShowWindowAsync(panel,SW_SHOW);Sleep(250);select(L"审查");
        check(until([]{return reports==2;}) && pongs==4 && generation!=first,"same ID receives no old replies");
        click(112);click(121);select(L"审查");
        check(until([]{return reports==3;}),"web opens when resume setting disabled");
        auto last=generation.load();
        click(113);Sleep(350);
        check(web->post(h,last,"probe","7")==WPH_NOT_FOUND,"no-resume closes web immediately");
        ShowWindowAsync(panel,SW_SHOW);Sleep(200);
        click(112);click(121);
        return;
    }
    check(web->post(h,first,"bad name","")==WPH_INVALID && web->post(h,first,"n","\xff")==WPH_INVALID &&
          web->post(h,first,"n",std::string(16385,'x').c_str())==WPH_INVALID,"invalid native payload rejected");
    select(L"通知设置");
    check(web->post(h,first,"late","")==WPH_NOT_FOUND,"late reply after navigation rejected");
    for(int n=0;n<20;n++) {
        select(L"审查");Sleep(10);select(L"接入示例");
        if(!until([]{return findPage()!=nullptr;},700)) throw std::runtime_error("switch to native");
    }
    select(L"审查");
    check(until([]{return reports==2;}) && !bad && generation!=first,"20 rapid web/native switches and fresh origin");
    check(web->post(h,first,"stale","")==WPH_NOT_FOUND,"stale generation cannot post to remount");
    auto g=generation.load();
    check(web->unregister_plugin(h)==WPH_OK && add()==WPH_OK && web->post(h,g,"stale","")==WPH_NOT_FOUND,
        "same ID re-registration does not accept stale reply");
    for(unsigned i=3;i<=8;i++) {
        select(L"审查");
        if(!until([i]{return reports==i;})) throw std::runtime_error("remount handshake");
        select(L"通知设置");
    }
    check(!bad && web->unregister_plugin(h)==WPH_OK,"six complete remounts with separate storage, blocked external and prior origins");
    check(WebStart(GetModuleHandleW(nullptr))==WPH_OK,"SDK web example starts");
    select(L"网页手记");Sleep(900);
    check(!retry() && WebStop()==WPH_OK,"example unregisters while mounted");
}
void WINAPI memoryReply(WphHandle h,uint64_t g,const char* name,const char*,void*) {
    if(!strcmp(name,"ready")) WphFindWebApiV1()->post(h,g,"state","星链观测");
}
void integration() {
    if(mode==L"--memory") {
        check(WebStart(GetModuleHandleW(nullptr))==WPH_OK,"SDK demo registered");
        auto root=std::filesystem::current_path()/L"web";
        for(int i=1;i<=9;i++) {
            auto id="probe.web."+std::to_string(i);
            auto title=L"网页样例"+std::to_wstring(i);
            WphWebPageV1 d{sizeof(d),1,id.c_str(),title.c_str(),L"1",root.c_str(),1,memoryReply,nullptr};
            WphHandle handle{};
            if(WphFindWebApiV1()->register_page(&d,&handle)!=WPH_OK) throw std::runtime_error("web fixture");
        }
        std::cout<<"PASS ten web pages registered"<<std::endl;
        Sleep(160000);return;
    }
    if(mode==L"--web-preview") {
        check(WebStart(GetModuleHandleW(nullptr))==WPH_OK,"SDK demo registered");
        Sleep(65000);return;
    }
    ShowWindowAsync(panel,SW_SHOW);Sleep(250);
    if(mode==L"--lifetime") lifetime();
    else webTests();
}
