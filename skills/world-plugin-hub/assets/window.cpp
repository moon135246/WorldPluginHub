// Adapter for a plugin-owned controller HWND on the plugin's UI thread.
// Choose an unused WM_APP message. Its handler must SHOW, never toggle.
// Call Start and Stop on one worker outside DllMain. Keep the controller
// alive until Stop succeeds. Use the plugin's queue instead for an overlay.
#include "WorldPluginHubLanguage.h"

namespace {
struct WindowEntry {
    HWND controller{};
    UINT showMessage{};
    UINT languageMessage{};
    WphHandle handle{};
} panel;

// On the plugin UI thread handle languageMessage: WPARAM is WPH_LANG_ZH/EN
// while hosted (hide the plugin switch) or WPH_LANG_NONE on detach (restore
// the independent language preference and the plugin switch). Do not persist
// the Hub preference to the plugin's own configuration.
void WINAPI changeLanguage(WphHandle, uint32_t language, HWND, void* context) {
    const auto& entry = *static_cast<const WindowEntry*>(context);
    PostMessageW(entry.controller, entry.languageMessage, language, 0);
}

BOOL WINAPI requestShow(HWND, void* context) {
    const auto& entry = *static_cast<const WindowEntry*>(context);
    return PostMessageW(entry.controller, entry.showMessage, 0, 0);
}
}

WphResult WindowStart(HWND controller, UINT showMessage, UINT languageMessage = 0) {
    if (panel.handle) return WPH_OK;
    if (!controller || showMessage < WM_APP || showMessage >= 0xC000) return WPH_INVALID;
    if (languageMessage && (languageMessage < WM_APP || languageMessage >= 0xC000 ||
                            languageMessage == showMessage)) return WPH_INVALID;
    const auto* api = WphFindApiV1();
    if (!api) return WPH_NOT_READY;

    panel.controller = controller;
    panel.showMessage = showMessage;
    panel.languageMessage = languageMessage;
    WphPluginV1 entry{};
    entry.size = sizeof(entry);
    entry.id = "example.window";
    entry.name = L"插件设置";
    entry.description = L"打开插件原有窗口";
    entry.context = &panel;
    entry.open_window = requestShow;
    WphHandle handle{};
    const auto status = api->register_plugin(&entry, &handle);
    if (status == WPH_OK) {
        panel.handle = handle;
        auto lang = WphFindLanguageApiV1();
        if (lang && languageMessage) {
            WphLocalizationV1 labels{sizeof(labels), WPH_LANGUAGE_ABI_V1};
            labels.name_en = L"Plugin settings";
            labels.description_en = L"Open the plugin window";
            labels.on_change = changeLanguage;
            if (lang->bind(handle, &labels) != WPH_OK) panel.languageMessage = 0;
        } else panel.languageMessage = 0;
    }
    return status;
}

WphResult WindowStop() {
    if (!panel.handle) return WPH_OK;
    const auto* api = WphFindApiV1();
    if (!api) return WPH_NOT_READY;
    const auto status = api->unregister_plugin(panel.handle);
    if (status == WPH_OK) {
        if (panel.languageMessage) changeLanguage(0, WPH_LANG_NONE, nullptr, &panel);
        panel = {};
    }
    return status;
}
