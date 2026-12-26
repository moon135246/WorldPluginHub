// Run --language first in a clean fixture, then --language-reopen in the same folder.
std::atomic<unsigned> calls{},observed{},webChanges{};
std::atomic<int> nested{};
void WINAPI observeLanguage(WphHandle h,uint32_t lang,HWND page,void* ctx) {
    if(ctx!=&observed || page || GetCurrentThreadId()!=GetWindowThreadProcessId(panel,nullptr)) return;
    observed=lang;
    nested=api->unregister_plugin(h);
    ++calls;
}
void WINAPI webLanguage(WphHandle,uint64_t g,const char* name,const char* text,void*) {
    if(strcmp(name,"seen")) return;
    generation=g;
    if(!strcmp(text,"zh")) webChanges=1;
    if(!strcmp(text,"en")) webChanges=2;
}
std::wstring windowLabel(HWND w) {
    wchar_t value[256]{};GetWindowTextW(w,value,256);return value;
}
void captureLanguage(const wchar_t* name) {
    if(!GetEnvironmentVariableW(L"WPH_CAPTURE_LANGUAGE",nullptr,0)) return;
    Sleep(350);
    RECT r{};GetClientRect(panel,&r);
    HDC screen=GetDC(panel),mem=CreateCompatibleDC(screen);
    BITMAPINFO info{};auto& bi=info.bmiHeader;
    bi.biSize=sizeof(bi);bi.biWidth=r.right;bi.biHeight=r.bottom;
    bi.biPlanes=1;bi.biBitCount=32;bi.biSizeImage=r.right*r.bottom*4;
    void* bits{};
    HBITMAP bm=CreateDIBSection(screen,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    auto old=SelectObject(mem,bm);
    bool rendered=PrintWindow(panel,mem,PW_CLIENTONLY|2)!=FALSE;
    GdiFlush();
    BITMAPFILEHEADER file{};
    file.bfType=0x4d42;file.bfOffBits=sizeof(file)+sizeof(bi);file.bfSize=file.bfOffBits+bi.biSizeImage;
    std::ofstream stream(std::filesystem::current_path()/name,std::ios::binary);
    stream.write((char*)&file,sizeof(file));stream.write((char*)&bi,sizeof(bi));
    if(bits) stream.write((char*)bits,bi.biSizeImage);
    SelectObject(mem,old);DeleteObject(bm);DeleteDC(mem);ReleaseDC(panel,screen);
    check(rendered && bits && stream.good(),"preview captured");
}
void languageTest(HMODULE dll) {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    constexpr int toggle=131;
    auto get=symbol<WphGetLanguageApi>(dll,"WorldPluginHub_GetLanguageApi");
    auto lang=WphFindLanguageApiV1();
    check(lang && !get(2) && !get(0),"optional language ABI negotiated independently");
    auto button=GetDlgItem(panel,toggle);
    ShowWindowAsync(panel,SW_SHOW);
    check(until([&]{return IsWindowVisible(button)!=FALSE;}),"language switch visible");
    auto containsRow=[](const wchar_t* title){
        return SendDlgItemMessageW(panel,111,LB_FINDSTRINGEXACT,WPARAM(-1),LPARAM(title))!=LB_ERR;
    };
    if(mode==L"--language-reopen") {
        check(lang->get_language()==WPH_LANG_EN && windowLabel(button)==L"中文" &&
              containsRow(L"Example plugin"),"English restored and late registrations localized");
        select(L"Example plugin");
        check(windowLabel(GetDlgItem(findPage(),1))==L"Enable example option","page created in saved language");
        click(toggle);
        check(lang->get_language()==WPH_LANG_ZH && containsRow(L"接入示例"),"return to Chinese");
        return;
    }
    check(lang->get_language()==WPH_LANG_ZH && windowLabel(button)==L"English","default Chinese, discoverable English switch");
    check(WebStart(GetModuleHandleW(nullptr))==WPH_OK,"register web metadata without opening browser");
    auto resize=[](int w,int h) {
        SetWindowPos(panel,nullptr,0,0,w,h,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    };
    resize(1440,810);
    captureLanguage(L"home-zh.bmp");
    RECT before{},after{};
    GetWindowRect(button,&before);
    SendMessageW(button,BM_SETSTATE,TRUE,0);
    captureLanguage(L"pressed.bmp");
    SendMessageW(button,BM_SETSTATE,FALSE,0);
    click(toggle);captureLanguage(L"home-en.bmp");
    GetWindowRect(button,&after);
    check(EqualRect(&before,&after) && windowLabel(button)==L"中文",
          "same click target after switching scripts");
    check(containsRow(L"Example plugin") && containsRow(L"Field notes") && containsRow(L"Notifications"),
          "all three example entries translated");
    WphPluginV1 desc{};desc.size=sizeof(desc);desc.name=L"原名称";desc.id="test.language";desc.open_window=launch;desc.context=&observed;
    WphHandle h{};
    check(api->register_plugin(&desc,&h)==WPH_OK && containsRow(L"原名称"),"legacy registration retains original label");
    WphLocalizationV1 binding{sizeof(binding),1};
    binding.on_change=observeLanguage;
    binding.size--;
    check(lang->bind(h,&binding)==WPH_INVALID,"short language descriptor rejected");
    binding.size++;binding.abi=2;
    check(lang->bind(h,&binding)==WPH_INVALID,"unknown localization ABI rejected");
    binding.abi=1;std::wstring label(129,L'A');binding.name_en=label.c_str();
    check(lang->bind(h,&binding)==WPH_INVALID && lang->bind(0,nullptr)==WPH_INVALID,"oversize name and null token rejected");
    label=L"External tool";binding.name_en=label.c_str();
    check(lang->bind(h,&binding)==WPH_OK && calls==1 && observed==WPH_LANG_EN && nested==WPH_BUSY,
        "initial language callback runs on UI thread, unregister guarded");
    label.assign(4,L'X');
    select(L"Example plugin");
    auto child=findPage();check(child!=nullptr,"native child found");
    SendDlgItemMessageW(child,1,BM_CLICK,0,0);
    click(toggle);
    check(observed==WPH_LANG_ZH && calls==2 && containsRow(L"原名称") &&
          windowLabel(GetDlgItem(child,1))==L"启用示例选项","active and inactive registrations notified, fallback name used");
    click(toggle);
    check(findPage()==child && windowLabel(GetDlgItem(child,1))==L"Enable example option" &&
          SendDlgItemMessageW(child,1,BM_GETCHECK,0,0)==BST_CHECKED && containsRow(L"External tool"),
          "page and edits survive, localized strings copied");
    SetWindowTextW(GetDlgItem(panel,110),L"接入示例");
    click(toggle);click(toggle);
    check(windowLabel(GetDlgItem(panel,110))==L"接入示例" && containsRow(L"Example plugin"),"bilingual search survives toggle");
    click(120);
    click(118);
    check(IsWindowVisible(button) && findPage()==child,"switch available with compact rail");
    captureLanguage(L"compact-en.bmp");
    click(toggle);click(toggle);click(118);
    select(L"Notifications");captureLanguage(L"plugin-en.bmp");
    auto form=FindWindowExW(FindWindowExW(panel,nullptr,L"Static",nullptr),nullptr,L"WorldPluginHub.Example.Controls.v1",nullptr);
    SendDlgItemMessageW(form,1,BM_CLICK,0,0);
    click(toggle);
    check(windowLabel(GetDlgItem(form,1))==L"启用通知" && SendDlgItemMessageW(form,1,BM_GETCHECK,0,0)==BST_CHECKED,
          "form relabels without resetting fields");
    click(112);click(toggle);
    check(windowLabel(GetDlgItem(panel,116))==L"Reset" && windowLabel(button)==L"中文","live settings translated");
    captureLanguage(L"settings-en.bmp");
    resize(885,525);
    captureLanguage(L"small-en.bmp");
    RECT langBox{},closeBox{};
    GetWindowRect(button,&langBox);GetWindowRect(GetDlgItem(panel,113),&closeBox);
    check(langBox.left>0 && langBox.right<closeBox.left && langBox.top<closeBox.bottom,
          "language button remains separate from Close at minimum size");
    auto count=calls.load();
    check(lang->bind(h,nullptr)==WPH_OK && containsRow(L"原名称"),"detach restores original name");
    click(toggle);
    check(calls==count && lang->bind(h,&binding)==WPH_OK,"detached subscription silent, rebind succeeds");
    check(api->unregister_plugin(h)==WPH_OK && lang->bind(h,&binding)==WPH_NOT_FOUND,"stale registration rejected");
    check(WebStop()==WPH_OK,"unopened web descriptor removed");
    // Run the real SDK bridge against the hosted browser. Keep the test files local.
    namespace fs=std::filesystem;
    auto root=fs::current_path()/L"language-web";
    fs::create_directories(root);
    fs::copy_file(fs::current_path()/L"web/bridge.js",root/L"bridge.js",fs::copy_options::overwrite_existing);
    std::ofstream(root/L"index.html")<<R"(<input><script src="bridge.js"></script><script src="check.js"></script>)";
    std::ofstream(root/L"check.js")<<R"(
        const field = document.querySelector("input");
        let first = true;
        wph.onLanguageChange(lang => {
            if (lang === "zh") field.value = "draft";
            if (wph.language === lang && (field.value === "draft" || first)) wph.send("seen",lang);
            first = false;
        });
    )";
    auto web=WphFindWebApiV1();
    WphWebPageV1 entry{sizeof(entry),1,"test.web-lang",L"Web language",L"1",root.c_str(),WPH_WEB_MESSAGES,webLanguage,nullptr};
    WphHandle wh{};
    check(web->register_page(&entry,&wh)==WPH_OK,"web language page registered");
    select(entry.name);
    check(until([]{return webChanges==1;},20000),"real WebView2 receives initial zh");
    auto first=generation.load();click(toggle);
    check(until([]{return webChanges==2;}) && generation==first,"web draft and generation retained when switching to en");
    click(117);webChanges=0;select(entry.name);
    check(until([first]{return generation!=first && webChanges==2;},15000),"remounted web page receives latest language");
    check(web->unregister_plugin(wh)==WPH_OK && calls==count+1,"unregistered callback never used again");
}
