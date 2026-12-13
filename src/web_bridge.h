#pragma once
#include "hub.h"
#include <deque>
#include <mutex>
#include <string_view>

namespace hub::web {
struct Message {std::string name,value;};
inline bool validName(std::string_view name) {
    return !name.empty() && name.size()<=48 &&
        name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-")==name.npos;
}
inline bool validText(std::string_view s) {
    return s.empty() || (s.size()<=WPH_WEB_MAX_BYTES && s.find('\0')==s.npos &&
        MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),nullptr,0)>0);
}
inline int hex(wchar_t c) {
    if(c>=L'0' && c<=L'9') return c-L'0';
    if(c>=L'A' && c<=L'F') return c-L'A'+10;
    if(c>=L'a' && c<=L'f') return c-L'a'+10;
    return -1;
}
// Accept exactly one JSON string in canonical ASCII form. Examining the JSON
// spelling prevents embedded NUL, escaped keys and non-string messages.
inline bool parse(std::wstring_view json,Message& m) {
    if(json.size()>3*WPH_WEB_MAX_BYTES+56 || !json.starts_with(L"\"wph1:") || json.back()!=L'"') return false;
    auto colon=json.find(L':',6);
    if(colon==json.npos || colon>54) return false;
    for(size_t i=6;i<colon;i++) {
        if(json[i]>127) return false;
        m.name+=char(json[i]);
    }
    if(!validName(m.name)) return false;
    for(size_t i=colon+1;i+1<json.size();i++) {
        wchar_t c=json[i];
        if(c==L'%') {
            if(i+3>=json.size()) return false;
            int hi=hex(json[++i]),lo=hex(json[++i]);
            if(hi<0 || lo<0) return false;
            m.value+=char(hi*16+lo);
        } else {
            if(c<33 || c>126 || c==L'"' || c==L'\\') return false;
            m.value+=char(c);
        }
    }
    return validText(m.value);
}
inline std::wstring encode(std::string_view name,std::string_view value) {
    std::wstring s=L"wph1:";
    s.append(name.begin(),name.end());s+=L':';
    constexpr auto digits=L"0123456789ABCDEF";
    for(unsigned char c:value) {
        s+=L'%';s+=digits[c/16];s+=digits[c%16];
    }
    return s;
}
// Only the outbound queue crosses threads. Never run COM or a client callback
// under this lock. The recipient is checked at enqueue and again at delivery.
struct Outbox {
    std::mutex lock;
    HWND target{};
    WphHandle handle{};
    uint64_t generation{};
    std::deque<std::wstring> replies;
    void bind(WphHandle h=0,uint64_t g=0) {
        std::lock_guard guard(lock);
        handle=h;generation=g;target=h?panel:nullptr;
        replies.clear();
    }
    WphResult send(WphHandle h,uint64_t g,std::wstring reply) {
        std::lock_guard guard(lock);
        if(h!=handle || g!=generation || !target) return WPH_NOT_FOUND;
        if(replies.size()>=64) return WPH_BUSY;
        replies.push_back(std::move(reply));
        if(replies.size()==1 && !PostMessageW(target,wake,0,0)) {
            replies.pop_back();return WPH_ERROR;
        }
        return WPH_OK;
    }
    auto take() {
        std::lock_guard guard(lock);
        std::deque<std::wstring> batch;
        batch.swap(replies);
        return batch;
    }
};
}
