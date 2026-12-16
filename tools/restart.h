// Included inside host.cpp. Run stages in order in a clean test directory.
// The operator opens the panel with the real shortcut once per process.
void restartTest(WphResult (WINAPI* stop)()) {
    using hub::workspace::Placement;
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    auto ini=std::filesystem::current_path()/L"WorldPluginHub"/L"settings.ini";
    auto saved=[&]{return hub::workspace::readPage(ini.c_str());};
    auto bounds=[](HWND w){RECT r{};GetWindowRect(w,&r);return r;};
    auto catalog=[] {return !IsWindowVisible(GetDlgItem(panel,117));};
    auto root=std::filesystem::current_path()/L"audit";
    WphWebPageV1 d{sizeof(d),1,"audit.web",L"网页改名",L"2",root.c_str(),1,onWeb,nullptr};
    WphHandle token{};
    auto addWeb=[&] {
        check(WphFindWebApiV1()->register_page(&d,&token)==WPH_OK,"web descriptor registered");
    };
    auto addWindow=[] {
        WphPluginV1 p{};p.size=sizeof(p);p.id="example.window";p.name=L"独立窗口";
        p.open_window=launch;p.context=&opens;
        check(api->register_plugin(&p,&launchHandle)==WPH_OK,"window entry registered");
    };
    if(mode==L"--restart-3") addWeb();
    if(mode==L"--restart-6" || mode==L"--restart-7") addWindow();
    auto previousRect=Placement::read(ini.c_str());
    Sleep(300);
    check(!IsWindowVisible(panel) && !findPage() && !reports && !opens,
          "no page created or window opened before first shortcut");
    std::cout<<"READY press F9"<<std::endl;
    check(until([]{return IsWindowVisible(panel)!=FALSE;},30000),"shortcut opens panel");
    SendMessageW(panel,WM_NULL,0,0);
    if(mode==L"--restart-1") {
        check(catalog() && !previousRect.width && saved().empty(),"clean startup shows directory");
        RECT r=bounds(panel);
        auto resize=[&](bool apply) {
            SendMessageW(panel,WM_NCLBUTTONDOWN,HTBOTTOMRIGHT,MAKELPARAM(r.right-2,r.bottom-2));
            auto pt=MAKELPARAM(r.right-r.left+55,r.bottom-r.top+33);
            SendMessageW(panel,WM_MOUSEMOVE,MK_LBUTTON,pt);
            SendMessageW(panel,apply?WM_LBUTTONUP:WM_CANCELMODE,0,pt);
        };
        resize(false);
        check(!Placement::read(ini.c_str()).width,"cancelled preview leaves settings alone");
        resize(true);
        auto changed=bounds(panel);
        auto after=Placement::read(ini.c_str());
        check(changed.right==r.right+57 && changed.bottom==r.bottom+35 &&
              after.width==changed.right-changed.left && after.height==changed.bottom-changed.top,
              "confirmed edge drag persists exact dimensions");
        select(L"接入示例");
        check(findPage() && saved()==L"plugin:example.hub-page","native ID saved without closing panel");
        check(stop()==WPH_OK && catalog() && saved()==L"plugin:example.hub-page",
              "shutdown unregister does not replace saved page");
    } else if(mode==L"--restart-2") {
        auto r=bounds(panel);
        auto pos=Placement::capture(r,bounds(game),GetDpiForWindow(panel),false);
        check(previousRect.width>0 && pos.width==previousRect.width && pos.height==previousRect.height &&
              pos.dx==previousRect.dx && pos.dy==previousRect.dy,"previous size and offset restored exactly");
        check(findPage() && IsWindowVisible(findPage()),"native page mounted on first open");
        d.name=L"原来的网页名";addWeb();select(d.name);
        check(until([]{return reports==1;},15000) && saved()==L"plugin:audit.web","web ID saved after roundtrip");
        ShowWindowAsync(panel,SW_MAXIMIZE);
        check(until([&]{return Placement::read(ini.c_str()).maximized==1;}),"maximize saved");
        click(113);
        check(!IsWindowVisible(panel) && saved()==L"plugin:audit.web","hide preserves web target");
    } else if(mode==L"--restart-3") {
        check(IsZoomed(panel) && until([]{return reports==1;},15000),"maximized and renamed web page restored");
        ShowWindowAsync(panel,SW_RESTORE);
        check(until([&]{return !IsZoomed(panel) && !Placement::read(ini.c_str()).maximized;}),
              "restore clears maximized state");
        auto r=bounds(panel);
        check(r.right-r.left==previousRect.width && r.bottom-r.top==previousRect.height,
              "restore from maximized uses saved normal rectangle");
    } else if(mode==L"--restart-4") {
        check(catalog(),"absent web plugin falls back to directory");
        addWeb();
        check(until([]{return reports==1;},15000),"late web registration restores on untouched directory");
        auto g=generation.load();
        click(113);
        Sleep(10800);
        check(!IsWindowVisible(panel) && saved()==L"plugin:audit.web" &&
              WphFindWebApiV1()->post(token,g,"probe","7")==WPH_NOT_FOUND,
              "automatic release retains target and rejects old replies");
        ShowWindowAsync(panel,SW_SHOW);
        check(until([]{return reports==2;},15000) && generation!=g && !bad,
              "released page remounts with a fresh generation");
    } else if(mode==L"--restart-5") {
        check(catalog(),"missing plugin still permits immediate navigation");
        click(112);addWeb();Sleep(600);
        check(!reports && saved()==L"settings" && IsWindowVisible(GetDlgItem(panel,121)),
              "late registration cannot steal settings page");
    } else if(mode==L"--restart-6") {
        check(IsWindowVisible(GetDlgItem(panel,121)),"platform settings restored");
        select(L"独立窗口");
        check(!opens && saved()==L"plugin:example.window","independent entry saved");
    } else if(mode==L"--restart-7") {
        check(!opens && IsWindowVisible(GetDlgItem(panel,114)),"restore entry without launching independent window");
        click(117);check(catalog() && saved().empty(),"explicit return to directory clears plugin target");
        click(112);click(121);select(L"接入示例");
        check(findPage() && saved().empty(),"resume off stops recording page");
    } else if(mode==L"--restart-8") {
        auto r=bounds(panel);
        check(catalog() && previousRect.width>0 && r.right-r.left==previousRect.width &&
              r.bottom-r.top==previousRect.height,"resume off keeps saved size and opens directory");
    } else throw std::runtime_error("unknown restart stage");
}
