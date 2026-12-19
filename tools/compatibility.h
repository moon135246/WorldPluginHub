// Included by the isolated host. All fault cases require the separate test
// DLL in a fresh fixture folder. The player DLL has no fault switch.
void simulate(const wchar_t* name) {
    if(!SetEnvironmentVariableW(L"WPH_TEST_FAIL",name))
        throw std::runtime_error("cannot set the process-local fixture");
}
std::string runtimeLog() {
    std::ifstream in("WorldPluginHub/runtime.log",std::ios::binary);
    return {std::istreambuf_iterator<char>(in),{}};
}
bool browserChild() {
    HANDLE list=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(list==INVALID_HANDLE_VALUE) throw std::runtime_error("process snapshot");
    PROCESSENTRY32W entry{sizeof(entry)};
    bool found=false;
    for(BOOL ok=Process32FirstW(list,&entry);ok;ok=Process32NextW(list,&entry)) {
        if(entry.th32ParentProcessID==GetCurrentProcessId() &&
           !_wcsicmp(entry.szExeFile,L"msedgewebview2.exe")) {found=true;break;}
    }
    CloseHandle(list);
    return found;
}
void compatibilityTest() {
    auto downloadVisible=[] {return IsWindowVisible(GetDlgItem(panel,130))!=FALSE;};
    ShowWindowAsync(panel,SW_SHOW);
    check(until([]{return IsWindowVisible(panel)!=FALSE;}),"panel visible");
    click(112);Sleep(200);
    check(IsWindowVisible(GetDlgItem(panel,128)) && !browserChild() &&
        runtimeLog().find("WebView2 runtime=")==std::string::npos,"settings do not start WebView2");
    check(!downloadVisible(),"no update link in settings");
    if(mode.starts_with(L"--dpi-")) {
        const bool legacy=mode==L"--dpi-missing";
        auto msg=runtimeLog();
        check(msg.find(legacy?"DPI thread=inherited":"DPI thread=PMv1")!=std::string::npos &&
            msg.find("initial DPI=0")==std::string::npos,"DPI fallback mode and nonzero scale");
        MINMAXINFO size{};
        SendMessageW(panel,WM_GETMINMAXINFO,0,(LPARAM)&size);
        check(size.ptMinTrackSize.x>0 && size.ptMinTrackSize.y>0,"resize limits remain usable");
        RECT rect{};GetWindowRect(panel,&rect);
        SendMessageW(panel,WM_DPICHANGED,MAKELONG(144,144),(LPARAM)&rect);
        SendMessageW(panel,WM_GETMINMAXINFO,0,(LPARAM)&size);
        check(size.ptMinTrackSize.x==885 && size.ptMinTrackSize.y==525,"150 percent notification applied");
        select(L"接入示例");
        check(findPage()!=nullptr && IsWindowVisible(findPage()),"native page works with DPI fallback");
        return;
    }
    auto root=std::filesystem::current_path()/L"audit";
    WphWebPageV1 d{sizeof(d),1,"compat.web",L"审查",L"1",root.c_str(),1,onWeb,nullptr};
    auto web=WphFindWebApiV1();
    WphHandle h{};
    check(web && web->register_page(&d,&h)==WPH_OK,"compatibility page registered");
    auto retry=[] {return IsWindowVisible(GetDlgItem(panel,114));};
    if(mode==L"--compat") {
        const wchar_t* cases[]={L"Runtime",L"Environment",L"Controller",
            L"ICoreWebView2_22",L"ICoreWebView2Controller4",L"ICoreWebView2Settings4",
            L"ICoreWebView2Controller4.put_AllowExternalDrop",
            L"ICoreWebView2Settings4.put_AreHostObjectsAllowed",
            L"ICoreWebView2_22.AddWebResourceRequestedFilterWithRequestSourceKinds",
            L"ICoreWebView2_22.add_PermissionRequested",
            L"ICoreWebView2_22.add_LaunchingExternalUriScheme",
            L"ICoreWebView2Settings.put_IsWebMessageEnabled(true)"};
        uint64_t g=0;
        for(auto feature:cases) {
            ++g;
            simulate(feature);
            auto offset=runtimeLog().size();
            std::string stage;
            for(auto c=feature;*c;++c) stage.push_back(static_cast<char>(*c));
            std::cout<<"simulate "<<stage<<std::endl;
            select(d.name);
            check(until(retry,22000),"blocked page offers retry");
            SendMessageW(panel,WM_NULL,0,0);
            auto delta=runtimeLog().substr(offset);
            if(g<=2) stage="CreateCoreWebView2EnvironmentWithOptions";
            if(g==3) stage="ICoreWebView2Environment.CreateCoreWebView2Controller";
            const char* hr=g==1?"80070002":g==2?"80070005":g==3?"80004005":g<=6?"80004002":"80070005";
            check(delta.find(stage+", HRESULT 0x"+hr)!=std::string::npos,"stage and HRESULT logged");
            const bool missing=stage=="ICoreWebView2_22" || stage=="ICoreWebView2Controller4" ||
                stage=="ICoreWebView2Settings4";
            check(downloadVisible()==missing && (delta.find("更新")!=std::string::npos)==missing,
                "update instructions only for missing mandatory security interfaces");
            if(missing) {
                check(delta.find("Microsoft Edge WebView2 Runtime")!=std::string::npos &&
                    delta.find("无需升级 Windows 或 Edge 浏览器")!=std::string::npos &&
                    delta.find("Evergreen 独立安装程序（x64）")!=std::string::npos,
                    "update targets the standalone runtime and explains how to install it");
            }
            check(!generation && !reports && !bad && delta.find("[test] Navigate")==std::string::npos &&
                delta.find("bridge enabled")==std::string::npos &&
                web->post(h,g,"probe","7")==WPH_NOT_FOUND,"no navigation, bridge, callback or reply");
            if(g>3) check(delta.find("controller closed")!=std::string::npos,"partial controller closed");
            if(g<std::size(cases)) {
                select(L"接入示例");
                check(findPage() && !retry() && !downloadVisible(),"native page survives failure without update prompt");
            }
        }
        simulate(nullptr);
        click(114);
        check(until([]{return reports==1;},20000) && !bad && generation>g && !retry() && !downloadVisible(),
            "retry after repair restores isolated two-way messaging");
        check(runtimeLog().find("[test] bridge enabled")!=std::string::npos &&
              runtimeLog().find("[test] Navigate")!=std::string::npos,"positive control for instrumentation");
        check(web->unregister_plugin(h)==WPH_OK,"unregister after repair");
        return;
    }
    const bool reduced=mode==L"--optional";
    if(reduced) simulate(L"no-memory");
    select(d.name);
    check(until([]{return reports==1;},20000) && !bad,"origin, Worker CSP and web handshake");
    check(!downloadVisible(),"no update link on a working page");
    auto first=generation.load();
    if(reduced) {
        auto msg=runtimeLog();
        check(msg.find("optional ICoreWebView2_3, HRESULT 0x80004002")!=std::string::npos &&
            msg.find("optional ICoreWebView2_19, HRESULT 0x80004002")!=std::string::npos,
            "both optional memory interfaces absent");
    }
    click(113);Sleep(2000);
    check(!IsWindowVisible(panel) && web->post(h,first,"probe","7")==WPH_OK,"hidden page retains queued reply");
    Sleep(400);
    check(!pongs,"no hidden delivery");
    ShowWindowAsync(panel,SW_SHOW);
    check(until([]{return pongs==1;}) && generation==first,"resume delivers exactly once");
    click(113);Sleep(9300);
    check(web->post(h,first,"probe","7")==WPH_OK,"not released before ten seconds");
    Sleep(1300);
    check(web->post(h,first,"probe","7")==WPH_NOT_FOUND,"opted-in page released");
    ShowWindowAsync(panel,SW_SHOW);
    check(until([]{return reports==2;},20000) && generation!=first && pongs==1 && !bad,
        "new generation, old replies discarded");
    if(!reduced) {
        auto live=generation.load();
        check(web->post(h,live,"draft","7")==WPH_OK && until([]{return pongs==2;}),"draft revokes release");
        click(113);Sleep(10600);
        check(web->post(h,live,"probe","7")==WPH_OK,"draft survives beyond ten seconds");
        ShowWindowAsync(panel,SW_SHOW);
        check(until([]{return pongs==3;}) && generation==live && reports==2,"draft resumes without reload");
    }
    check(web->unregister_plugin(h)==WPH_OK,"unregister after idle");
}
