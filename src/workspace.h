#pragma once
#include <windows.h>
#include <algorithm>
#include <cwchar>
#include <string>

namespace hub::workspace {
constexpr int minWidth=590,minHeight=350;
constexpr int defaultWidth=840,defaultHeight=488;
constexpr int minOpacity=50,fullOpacity=100;
constexpr int clampOpacity(int percent) {
    return std::clamp(percent,minOpacity,fullOpacity);
}
constexpr BYTE opacityAlpha(int percent) {
    return BYTE((clampOpacity(percent)*255+50)/100);
}
inline int readOpacity(const wchar_t* ini) {
    wchar_t buf[24]{};
    auto n=GetPrivateProfileStringW(L"Hub",L"Opacity",L"",buf,24,ini);
    if(!n || n>=23) return fullOpacity;
    wchar_t* end{};
    auto value=std::wcstol(buf,&end,10);
    if(end==buf || *end) return fullOpacity;
    return clampOpacity(int(value));
}

// Store the normal rectangle as pixels at the original DPI. Center-relative
// offsets keep it with the game when its monitor or window position changes.
struct Placement {
    int width{},height{},dx{},dy{},dpi{96},maximized{};
    bool operator==(const Placement&) const = default;

    static Placement read(const wchar_t* ini) {
        wchar_t buf[128]{};
        auto n=GetPrivateProfileStringW(L"Hub",L"WindowPlacement",L"",buf,128,ini);
        if(!n || n>=127) return {};
        Placement p;
        const wchar_t* s=buf;
        for(int* out:{&p.width,&p.height,&p.dx,&p.dy,&p.dpi,&p.maximized}) {
            wchar_t* end{};
            long value=std::wcstol(s,&end,10);
            if(end==s || value< -131072 || value>131072) return {};
            *out=int(value);
            if(out==&p.maximized) {
                if(*end) return {};
            } else {
                if(*end!=L',') return {};
                s=end+1;
            }
        }
        if(p.width<=0 || p.height<=0 || p.dpi<48 || p.dpi>960 ||
           (p.maximized!=0 && p.maximized!=1)) return {};
        return p;
    }

    bool write(const wchar_t* ini) const {
        wchar_t buf[128]{};
        swprintf_s(buf,L"%d,%d,%d,%d,%d,%d",width,height,dx,dy,dpi,maximized);
        return WritePrivateProfileStringW(L"Hub",L"WindowPlacement",buf,ini)!=FALSE;
    }
    static Placement capture(RECT normal,RECT owner,int currentDpi,bool zoomed) {
        int w=normal.right-normal.left,h=normal.bottom-normal.top;
        return {w,h,normal.left-(owner.left+owner.right-w)/2,
            normal.top-(owner.top+owner.bottom-h)/2,currentDpi,zoomed};
    }
    RECT fit(RECT owner,RECT work,int currentDpi) const {
        auto size=[&](int saved,int fallback,int gameSize,int available,int minimum) {
            int want=saved?MulDiv(saved,currentDpi,dpi):std::min(gameSize,MulDiv(fallback,currentDpi,96));
            return std::clamp(want,std::min(available,MulDiv(minimum,currentDpi,96)),available);
        };
        int w=size(width,defaultWidth,owner.right-owner.left,work.right-work.left,minWidth);
        int h=size(height,defaultHeight,owner.bottom-owner.top,work.bottom-work.top,minHeight);
        LONG x=(owner.left+owner.right-w)/2+MulDiv(dx,currentDpi,dpi);
        LONG y=(owner.top+owner.bottom-h)/2+MulDiv(dy,currentDpi,dpi);
        x=std::clamp(x,work.left,work.right-w);
        y=std::clamp(y,work.top,work.bottom-h);
        return {x,y,x+w,y+h};
    }
};

// Descriptors and handles die with their process. Only the public ID crosses
// restarts. A prefix keeps IDs such as "settings" distinct from built-in views.
inline std::wstring pluginKey(const std::string& id) {
    return L"plugin:"+std::wstring(id.begin(),id.end());
}
inline std::wstring readPage(const wchar_t* ini) {
    wchar_t key[105]{}; // "plugin:" + 96 characters, terminator and truncation sentinel
    auto n=GetPrivateProfileStringW(L"Hub",L"LastPage",L"",key,105,ini);
    if(n>=104) return {};
    std::wstring value(key);
    if(value==L"settings") return value;
    if(!value.starts_with(L"plugin:") || n<=7 ||
       value.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789._-",7)!=std::wstring::npos) return {};
    return value;
}
}
