#pragma once
#include "hub.h"
#include <array>
#include <filesystem>

namespace hub {
struct Shortcuts {
    struct Pair {
        int first=VK_HOME, second=VK_F9;
        bool has(int v) const {return v && (first==v || second==v);}
    } keys;
    int recording=0;
    std::array<bool,2> held{};

    static bool allowed(int v) {
        return (v>='0' && v<='9') || (v>='A' && v<='Z') ||
            (v>=VK_F1 && v<=VK_F24) || (v>=VK_NUMPAD0 && v<=VK_DIVIDE && v!=VK_SEPARATOR) ||
            (v>=VK_PRIOR && v<=VK_DOWN) || v==VK_INSERT || v==VK_DELETE ||
            (v>=VK_OEM_1 && v<=VK_OEM_3) || (v>=VK_OEM_4 && v<=VK_OEM_7) ||
            v==VK_OEM_102 || v==VK_SPACE || v==VK_PAUSE || v==VK_SCROLL ||
            v==VK_CAPITAL || v==VK_TAB || v==VK_RETURN || v==VK_BACK;
    }
    static bool typingKey(int v) {
        return (v>='0' && v<='Z') || (v>=VK_NUMPAD0 && v<=VK_DIVIDE) || v>=VK_OEM_1 ||
               v==VK_SPACE || v==VK_TAB || v==VK_BACK || v==VK_RETURN || v==VK_DELETE ||
               (v>=VK_PRIOR && v<=VK_DOWN);
    }
    static std::wstring name(int v) {
        if(!v) return tr(L"添加按键",L"Add key");
        if(v>=VK_F1 && v<=VK_F24) return L"F"+std::to_wstring(v-VK_F1+1);
        if((v>='0' && v<='9') || (v>='A' && v<='Z')) return std::wstring(1,wchar_t(v));
        if(v>=VK_NUMPAD0 && v<=VK_NUMPAD9) return L"Num "+std::to_wstring(v-VK_NUMPAD0);
        switch(v) {
        case VK_HOME:return L"Home"; case VK_END:return L"End";
        case VK_PRIOR:return L"PgUp"; case VK_NEXT:return L"PgDn";
        case VK_INSERT:return L"Insert"; case VK_DELETE:return L"Delete";
        case VK_SPACE:return L"Space"; case VK_BACK:return L"Backspace";
        case VK_RETURN:return L"Enter"; case VK_CAPITAL:return L"Caps Lock";
        case VK_SCROLL:return L"Scroll Lock";
        case VK_UP:return L"Up"; case VK_DOWN:return L"Down";
        case VK_LEFT:return L"Left"; case VK_RIGHT:return L"Right";
        }
        wchar_t buf[48]{};
        UINT scan=MapVirtualKeyW(v,MAPVK_VK_TO_VSC_EX);
        if(scan && GetKeyNameTextW(LONG(((scan&255)<<16) | (scan&0xff00?1<<24:0)),buf,48)>0)
            return buf;
        return L"VK "+std::to_wstring(v);
    }
    std::wstring text() const {
        return keys.second?name(keys.first)+L" / "+name(keys.second):name(keys.first);
    }
    static bool down(int v) {return v && (GetAsyncKeyState(v)&0x8000)!=0;}
    static bool plain(bool async) {
        for(int mod:{VK_CONTROL,VK_SHIFT,VK_MENU,VK_LWIN,VK_RWIN})
            if(async?down(mod):(GetKeyState(mod)&0x8000)!=0) return false;
        return true;
    }
    bool sample() {
        std::array<bool,2> now{down(keys.first),down(keys.second)};
        bool edge=(now[0]&&!held[0]) || (now[1]&&!held[1]);
        held=now;return edge;
    }
    bool store(const std::filesystem::path& ini,Pair proposed) {
        auto write=[&](const wchar_t* key,int v) {
            return WritePrivateProfileStringW(L"Hub",key,std::to_wstring(v).c_str(),ini.c_str())!=FALSE;
        };
        // Keep the first key readable by existing clients. An explicit second
        // (including 0 for none) distinguishes migrated settings from v0.3.
        if(!write(L"ToggleVK2",proposed.second)) return false;
        if(!write(L"ToggleVK",proposed.first)) {
            write(L"ToggleVK2",keys.second);return false;
        }
        keys=proposed;sample();return true;
    }
    void load(const std::filesystem::path& ini) {
        int a=GetPrivateProfileIntW(L"Hub",L"ToggleVK",0,ini.c_str());
        int b=GetPrivateProfileIntW(L"Hub",L"ToggleVK2",-1,ini.c_str());
        if(allowed(a) && !(a==VK_F10 && b==-1)) keys={a,allowed(b)&&b!=a?b:0};
        if(keys.first!=a || keys.second!=b) store(ini,keys);
        sample();
    }
};
}
