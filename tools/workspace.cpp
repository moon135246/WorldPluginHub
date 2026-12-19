// Offline checks. Only write a fresh INI in the supplied test directory.
#include "../src/workspace.h"
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool ok,const char* label) {
    if(!ok) throw std::runtime_error(label);
    std::cout<<"PASS "<<label<<std::endl;
}
}

int wmain(int argc,wchar_t** argv) try {
    using namespace hub::workspace;
    if(argc!=2 || !std::filesystem::path(argv[1]).is_absolute()) return 2;
    auto file=std::filesystem::path(argv[1])/(L"workspace-"+std::to_wstring(GetCurrentProcessId())+L".ini");
    if(std::filesystem::exists(file)) return 2;
    const auto ini=file.c_str();
    auto put=[ini](const wchar_t* key,const std::wstring& value) {
        if(!WritePrivateProfileStringW(L"Hub",key,value.c_str(),ini)) throw std::runtime_error("write fixture");
    };
    put(L"ToggleVK",L"36");put(L"ToggleVK2",L"120");put(L"Compact",L"1");
    check(readOpacity(ini)==100 && opacityAlpha(100)==255,"opacity defaults to fully opaque");
    for(const auto& [raw,expected]:{std::pair{L"0",50},std::pair{L"-1",50},std::pair{L"49",50},
            std::pair{L"50",50},std::pair{L"73",73},std::pair{L"101",100},std::pair{L"90%",100},
            std::pair{L"broken",100},std::pair{L"11111111111111111111111111111",100}}) {
        put(L"Opacity",raw);
        check(readOpacity(ini)==expected,"opacity validates saved value");
    }
    check(opacityAlpha(-1)==128 && opacityAlpha(50)==128 && opacityAlpha(73)==186 &&
          opacityAlpha(200)==255,"window alpha always between half and full");
    const RECT owner{0,0,1920,1080},work{0,0,1920,1040};
    auto clean=Placement::read(ini).fit(owner,work,96);
    check(clean.left==540 && clean.right==1380 && clean.top==296 && clean.bottom==784 &&
          readPage(ini).empty(),"1.0.0 settings use centered defaults");
    RECT original{232,146,1549,913};
    auto p=Placement::capture(original,owner,144,true);
    check(p.write(ini) && Placement::read(ini)==p,"odd pixel dimensions round trip at 150 percent");
    auto restored=p.fit(owner,work,144);
    check(EqualRect(&restored,&original),"normal rectangle preserved exactly");
    auto scaled=p.fit(owner,work,96);
    check(scaled.right-scaled.left==878 && scaled.bottom-scaled.top==511 &&
          scaled.left==475 && scaled.top==277,"150 to 100 percent scales size and relative offset");
    RECT negative{-1280,-120,0,600};
    Placement large{3200,1850,12000,-12000,96,0};
    auto clipped=large.fit(negative,negative,144);
    check(EqualRect(&clipped,&negative),"smaller monitor at negative coordinates clips oversized saved bounds");
    Placement tinyWindow{1,1,-8400,9000,96,0};
    auto limited=tinyWindow.fit(owner,work,144);
    check(limited.left==0 && limited.bottom==1040 && limited.right==885 && limited.top==515,
          "tiny dimensions and offscreen position fit current work area");
    for(auto invalid:{L"10,20",L"1,-1,0,0,96,0",L"9999999999999,5,0,0,96,1",L"1,1,1,1,0,1",
                      L"123,123,0,0,96,2",L"1000,800,1,1,96,0,unexpected"}) {
        put(L"WindowPlacement",invalid);
        check(Placement::read(ini)==Placement{},"malformed placement ignored");
    }
    auto id=pluginKey(std::string(96,'z'));
    put(L"LastPage",id);check(readPage(ini)==id,"maximum 96-character plugin ID preserved");
    put(L"LastPage",id+L"x");check(readPage(ini).empty(),"overlong ID cannot select a valid prefix");
    put(L"LastPage",L"plugin:settings");check(readPage(ini)==L"plugin:settings","ID cannot collide with built-in settings");
    put(L"LastPage",L"plugin:../invalid");check(readPage(ini).empty(),"invalid plugin ID ignored");
    check(GetPrivateProfileIntW(L"Hub",L"ToggleVK",0,ini)==36 &&
          GetPrivateProfileIntW(L"Hub",L"ToggleVK2",0,ini)==120 &&
          GetPrivateProfileIntW(L"Hub",L"Compact",0,ini)==1,"unrelated preferences preserved");
    return 0;
} catch(const std::exception& e) {
    std::cerr<<"FAIL "<<e.what()<<std::endl;return 1;
}
