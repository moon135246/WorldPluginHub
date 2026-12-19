// Included by host.cpp. Use the same isolated directory for --opacity
// followed by --opacity-reopen, with a fresh settings file for the first run.
void opacityTest() {
    constexpr int settings=112,closePanel=113,catalog=117,inset=123,slider=128,reset=129;
    auto ini=std::filesystem::current_path()/L"WorldPluginHub"/L"settings.ini";
    auto stored=[&] {return GetPrivateProfileIntW(L"Hub",L"Opacity",0,ini.c_str());};
    auto position=[](int id){return int(SendDlgItemMessageW(panel,id,TBM_GETPOS,0,0));};
    auto slide=[](int id,int value,int code) {
        SendDlgItemMessageW(panel,id,TBM_SETPOS,TRUE,value);
        SendMessageW(panel,WM_HSCROLL,MAKEWPARAM(code,value),(LPARAM)GetDlgItem(panel,id));
    };
    auto alpha=[](int percent) {
        auto style=GetWindowLongPtrW(panel,GWL_EXSTYLE);
        if(style&WS_EX_TRANSPARENT) return false;
        if(percent==100) return !(style&WS_EX_LAYERED);
        BYTE a{};DWORD flags{};
        return (style&WS_EX_LAYERED) && GetLayeredWindowAttributes(panel,nullptr,&a,&flags) &&
               flags==LWA_ALPHA && a==BYTE((percent*255+50)/100);
    };
    const bool reopen=mode==L"--opacity-reopen",low=mode==L"--opacity-low";
    const int initial=reopen?73:low?50:100;
    check(!IsWindowVisible(panel) && alpha(initial) && position(slider)==initial,
          "safe opacity set before first show");
    ShowWindowAsync(panel,SW_SHOW);
    check(until([]{return IsWindowVisible(panel)!=FALSE;}),"panel visible");
    click(settings);
    HWND control=GetDlgItem(panel,slider);
    check(IsWindowVisible(control) && IsWindowVisible(GetDlgItem(panel,reset)) &&
          SendMessageW(control,TBM_GETRANGEMIN,0,0)==50 && SendMessageW(control,TBM_GETRANGEMAX,0,0)==100,
          "settings expose restricted slider and reset");
    if(reopen || low) {
        click(reset);
        check(alpha(100) && stored()==100 && position(slider)==100,"one click restores ordinary opaque window");
        return;
    }
    check(!stored() && alpha(100),"untouched settings do not rewrite opacity");
    slide(slider,0,TB_THUMBTRACK);
    check(position(slider)==50 && alpha(50) && !stored(),"drag previews at minimum without file writes");
    slide(slider,73,TB_THUMBTRACK);
    check(alpha(73) && !stored(),"live adjustment does not write intermediate values");
    slide(slider,73,TB_ENDTRACK);
    check(stored()==73 && alpha(73),"release saves percent");
    slide(inset,2,TB_ENDTRACK);
    check(GetPrivateProfileIntW(L"Hub",L"Margin",0,ini.c_str())==8 &&
          position(slider)==73 && alpha(73),"margin stays independent");
    SendMessageW(control,WM_KEYDOWN,VK_RIGHT,0);
    SendMessageW(control,WM_KEYUP,VK_RIGHT,0);
    check(position(slider)==74 && stored()==74 && alpha(74),"arrow keys adjust by one percent");
    click(reset);
    check(alpha(100) && position(slider)==100 && stored()==100,"reset removes layered rendering");
    slide(slider,50,TB_ENDTRACK);
    click(catalog);
    check(alpha(50) && !IsWindowVisible(control) && !IsWindowVisible(GetDlgItem(panel,reset)),
          "catalog retains minimum opacity and hides settings controls");
    select(L"接入示例");
    auto page=findPage();
    check(page && IsWindowVisible(page) && alpha(50),"native page mounted at minimum opacity");
    SendDlgItemMessageW(page,1,BM_CLICK,0,0);
    check(SendDlgItemMessageW(page,1,BM_GETCHECK,0,0)==BST_CHECKED,"native child accepts input");
    auto root=std::filesystem::current_path()/L"audit";
    WphWebPageV1 d{sizeof(d),1,"audit.web",L"网页检查",L"1",root.c_str(),1,onWeb,nullptr};
    WphHandle h{};
    auto web=WphFindWebApiV1();
    check(web && web->register_page(&d,&h)==WPH_OK,"web page registered");
    select(d.name);
    check(until([]{return reports==1;},20000) && !bad && alpha(50),"WebView2 handshake at minimum opacity");
    check(web->unregister_plugin(h)==WPH_OK && alpha(50),"unregister retains opacity");
    click(settings);
    slide(slider,73,TB_THUMBTRACK);
    click(closePanel);
    check(!IsWindowVisible(panel) && stored()==73,"closing during preview commits last visible value");
    ShowWindowAsync(panel,SW_SHOW);
    check(until([]{return IsWindowVisible(panel)!=FALSE;}) && alpha(73) &&
          position(inset)==2 && position(slider)==73,"hide and show preserve both sliders");
}
