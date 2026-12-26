#pragma once
#include "hub.h"
#include <filesystem>
#include <memory>
#include <thread>

namespace hub::web {
namespace fs=std::filesystem;
struct Resource {
    const wchar_t* mime;
    std::vector<BYTE> bytes;
};
// Snapshot the dedicated static tree off the STA. Browser URLs are only
// dictionary keys. Never resolve or open a path supplied by JavaScript.
struct Assets {
    std::atomic<bool> cancelled{},done{};
    std::map<std::wstring,Resource> files;
    WebFailure error{};
    struct File {
        HANDLE h;
        ~File(){if(h!=INVALID_HANDLE_VALUE) CloseHandle(h);}
        std::wstring path() const {
            wchar_t buf[4096];
            auto n=GetFinalPathNameByHandleW(h,buf,DWORD(std::size(buf)),0);
            return n && n<std::size(buf)?std::wstring(buf,n):L"";
        }
    };
    static const wchar_t* mime(const fs::path& path) {
        static constexpr struct {const wchar_t* ext;const wchar_t* type;} types[]={
            {L".html",L"text/html; charset=utf-8"},{L".css",L"text/css; charset=utf-8"},
            {L".js",L"text/javascript; charset=utf-8"},{L".mjs",L"text/javascript; charset=utf-8"},
            {L".json",L"application/json; charset=utf-8"},{L".png",L"image/png"},
            {L".webp",L"image/webp"},{L".jpg",L"image/jpeg"},{L".jpeg",L"image/jpeg"},
            {L".gif",L"image/gif"},{L".svg",L"image/svg+xml"},{L".ico",L"image/x-icon"},
            {L".woff",L"font/woff"},{L".woff2",L"font/woff2"},{L".ttf",L"font/ttf"}};
        auto ext=path.extension().wstring();
        for(auto& t:types) if(!_wcsicmp(t.ext,ext.c_str())) return t.type;
        return nullptr;
    }
    WebFailure read(const fs::path& root) {
        constexpr WebFailure unsafe{L"资源目录不安全。请使用本地独立目录，并移除链接或重解析点。",L"Choose a dedicated local folder without links or reparse points."};
        constexpr WebFailure invalid{L"无法读取网页文件。请检查目录、文件名和读取权限。",L"Cannot read the page files. Check names and permissions."};
        constexpr WebFailure limit{L"网页资源超过限制。请检查资源大小、文件数和目录深度。",L"Page resources exceed the size, count or directory depth limit."};
        if(GetDriveTypeW(root.root_path().c_str())!=DRIVE_FIXED || root==root.root_path()) return unsafe;
        fs::path part;
        for(auto& segment:root) {
            part/=segment;
            if(part==root.root_name()) continue;
            auto attr=GetFileAttributesW(part.c_str());
            if(attr==INVALID_FILE_ATTRIBUTES) return invalid;
            if(attr&FILE_ATTRIBUTE_REPARSE_POINT) return unsafe;
        }
        File folder{CreateFileW(root.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE,
            nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,nullptr)};
        auto finalRoot=folder.path();
        if(finalRoot.size()<=7 || !finalRoot.starts_with(L"\\\\?\\") || finalRoot[5]!=L':') return unsafe;
        if(finalRoot.back()!=L'\\') finalRoot+=L'\\';
        size_t total=0,count=0;
        for(fs::recursive_directory_iterator it(root),end;it!=end;++it) {
            if(cancelled) return invalid;
            if(++count>512 || it.depth()>12) return limit;
            auto path=it->path();
            if(GetFileAttributesW(path.c_str())&FILE_ATTRIBUTE_REPARSE_POINT) return unsafe;
            if(it->is_directory()) continue;
            auto type=mime(path);
            if(!type) continue;
            auto key=path.lexically_relative(root).generic_wstring();
            if(key.empty() || key.size()>512 || key.find_first_not_of(
                L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-./@")!=std::wstring::npos) return invalid;
            File file{CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,nullptr)};
            BY_HANDLE_FILE_INFORMATION fi{};
            if(file.h==INVALID_HANDLE_VALUE || !GetFileInformationByHandle(file.h,&fi)) return invalid;
            if((fi.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT) || fi.nNumberOfLinks!=1 ||
                !file.path().starts_with(finalRoot)) return unsafe;
            if(fi.nFileSizeHigh || fi.nFileSizeLow>8*1024*1024 || (total+=fi.nFileSizeLow)>32*1024*1024) return limit;
            auto& item=files[key];
            item.mime=type;item.bytes.resize(fi.nFileSizeLow);
            DWORD n{};
            if(!ReadFile(file.h,item.bytes.data(),fi.nFileSizeLow,&n,nullptr) || n!=fi.nFileSizeLow) return invalid;
        }
        if(!files.contains(L"index.html") || files.at(L"index.html").bytes.empty()) return {L"找不到有效的 index.html，请检查插件的网页资源。",L"Missing or empty index.html. Check the plugin files."};
        return nullptr;
    }
};
inline auto snapshot(const std::wstring& root,HWND target) {
    auto assets=std::make_shared<Assets>();
    std::thread([assets,root,target]{
        try {assets->error=assets->read(root);}
        catch(...) {assets->error={L"网页资源读取失败，请检查插件目录。",L"Cannot read page resources. Check the plugin folder."};}
        assets->done=true;
        if(!assets->cancelled) PostMessageW(target,wake,0,0);
    }).detach();
    return assets;
}
}
