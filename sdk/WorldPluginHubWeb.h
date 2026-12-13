#pragma once
/* Optional local web pages, Windows x64. Independent of the native v1 table. */
#include "WorldPluginHub.h"
#ifdef __cplusplus
extern "C" {
#endif
enum { WPH_WEB_ABI_V1=1, WPH_WEB_MESSAGES=1, WPH_WEB_MAX_BYTES=16384 };
/* UI thread. Copy strings before returning. Both tokens are needed for a reply. */
typedef void (WINAPI *WphWebMessage)(WphHandle handle, uint64_t generation,
    const char *event_name, const char *utf8, void *context);

typedef struct WphWebPageV1 {
    uint32_t size;
    uint32_t abi;
    const char *id;
    const wchar_t *name;
    const wchar_t *version;
    const wchar_t *root; /* Absolute local directory containing index.html */
    uint32_t permissions; /* 0 for static pages, WPH_WEB_MESSAGES enables both directions */
    WphWebMessage on_message;
    void *context;
} WphWebPageV1;

typedef struct WphWebApiV1 {
    uint32_t size;
    uint32_t abi;
    WphResult (WINAPI *register_page)(const WphWebPageV1*, WphHandle*);
    WphResult (WINAPI *unregister_plugin)(WphHandle);
    /* Nonblocking. WPH_OK means queued. A reply is dropped if the page goes away. */
    WphResult (WINAPI *post)(WphHandle, uint64_t generation, const char *event_name, const char *utf8);
} WphWebApiV1;
typedef const WphWebApiV1 *(WINAPI *WphGetWebApi)(uint32_t abi);

static inline const WphWebApiV1 *WphFindWebApiV1(void) {
    HMODULE module = GetModuleHandleW(L"WorldPluginHub.dll");
    if (!module) return NULL;
    FARPROC symbol = GetProcAddress(module,"WorldPluginHub_GetWebApi");
    if (!symbol) return NULL;
    WphGetWebApi get;
    memcpy(&get,&symbol,sizeof(get));
    const WphWebApiV1 *api=get(WPH_WEB_ABI_V1);
    return api && api->abi==WPH_WEB_ABI_V1 && api->size>=sizeof(*api) ? api : NULL;
}
#ifdef __cplusplus
}
#endif
