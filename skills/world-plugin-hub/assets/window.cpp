// Adapter for a plugin-owned controller HWND on the plugin's UI thread.
// Choose an unused WM_APP message. Its handler must SHOW, never toggle.
// Call Start and Stop on one worker outside DllMain. Keep the controller
// alive until Stop succeeds. Use the plugin's queue instead for an overlay.
#include "WorldPluginHub.h"

namespace {
struct WindowEntry {
    HWND controller{};
    UINT showMessage{};
    WphHandle handle{};
} panel;

BOOL WINAPI requestShow(HWND, void* context) {
    const auto& entry = *static_cast<const WindowEntry*>(context);
    return PostMessageW(entry.controller, entry.showMessage, 0, 0);
}
}

WphResult WindowStart(HWND controller, UINT showMessage) {
    if (panel.handle) return WPH_OK;
    if (!controller || showMessage < WM_APP || showMessage >= 0xC000) return WPH_INVALID;
    const auto* api = WphFindApiV1();
    if (!api) return WPH_NOT_READY;

    panel.controller = controller;
    panel.showMessage = showMessage;
    WphPluginV1 entry{};
    entry.size = sizeof(entry);
    entry.id = "example.window";
    entry.name = L"插件设置";
    entry.description = L"打开插件原有窗口";
    entry.context = &panel;
    entry.open_window = requestShow;
    WphHandle handle{};
    const auto status = api->register_plugin(&entry, &handle);
    if (status == WPH_OK) panel.handle = handle;
    return status;
}

WphResult WindowStop() {
    if (!panel.handle) return WPH_OK;
    const auto* api = WphFindApiV1();
    if (!api) return WPH_NOT_READY;
    const auto status = api->unregister_plugin(panel.handle);
    if (status == WPH_OK) panel = {};
    return status;
}
