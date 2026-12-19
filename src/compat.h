#pragma once
#include <windows.h>
#include <bit>
#include <string>

namespace hub::compat {
// Only the separately linked diagnostic DLL can simulate unavailable features.
#ifdef WPH_COMPAT_TEST
inline bool missing(const wchar_t* feature) noexcept {
    wchar_t value[128]{};
    auto n=GetEnvironmentVariableW(L"WPH_TEST_FAIL",value,128);
    return n && n<128 && (!wcscmp(value,feature) ||
        (!wcscmp(value,L"no-dpi") && (!wcscmp(feature,L"SetThreadDpiAwarenessContext") ||
                                     !wcscmp(feature,L"GetDpiForWindow"))) ||
        (!wcscmp(value,L"no-memory") && (!wcscmp(feature,L"ICoreWebView2_3") ||
                                        !wcscmp(feature,L"ICoreWebView2_19"))));
}
#else
constexpr bool missing(const wchar_t*) noexcept {return false;}
#endif

template<typename Fn>
inline Fn lookup(const wchar_t* module,const char* name) noexcept {
    auto lib=GetModuleHandleW(module);
    return lib?std::bit_cast<Fn>(GetProcAddress(lib,name)):nullptr;
}
// The Hub owns this STA for its entire lifetime. Never change the host process.
inline const wchar_t* initThreadDpi() noexcept {
    using SetContext=DPI_AWARENESS_CONTEXT(WINAPI*)(DPI_AWARENESS_CONTEXT);
    auto set=missing(L"SetThreadDpiAwarenessContext")?nullptr:
        lookup<SetContext>(L"user32.dll","SetThreadDpiAwarenessContext");
    if(set) {
        if(!missing(L"PMv2") && set(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) return L"PMv2";
        if(set(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE)) return L"PMv1";
    }
    return L"inherited";
}
inline int windowDpi(HWND window) noexcept {
    using GetDpi=UINT(WINAPI*)(HWND);
    static const auto get=missing(L"GetDpiForWindow")?nullptr:
        lookup<GetDpi>(L"user32.dll","GetDpiForWindow");
    if(get && window) if(auto dpi=get(window)) return int(dpi);
    int dpi=0;
    if(HDC dc=GetDC(window)) {
        dpi=GetDeviceCaps(dc,LOGPIXELSX);
        ReleaseDC(window,dc);
    }
    return dpi>0?dpi:96;
}
// Diagnostics only. A version number must never decide which features are safe.
inline std::wstring systemVersion() {
    using Version=LONG(WINAPI*)(OSVERSIONINFOW*);
    auto version=lookup<Version>(L"ntdll.dll","RtlGetVersion");
    OSVERSIONINFOW info{sizeof(info)};
    if(!version || version(&info)!=0) return L"Windows 版本未知";
    return L"Windows Build "+std::to_wstring(info.dwBuildNumber);
}
}
