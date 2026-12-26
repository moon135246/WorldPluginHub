[简体中文](接入指南.md) · **English**　|　[Web integration](WEB_INTEGRATION.en.md)

# World Plugin Hub SDK v1

This SDK targets World Plugin Hub 1.0.4 and retains ABI v1 from 0.1.0. Keep the integration code in your plugin project. Your plugin decides when to register, how to present its UI and which operations must run on the game thread.

- **DPI scaling (1.0.3).** The Hub’s fallback covers its own windows. If you support systems without newer DPI functions, check your DLL’s imports too. Both `example.cpp` and the controls example call `GetDpiForWindow` directly. For older systems, look up that function with `GetProcAddress`, fall back to `LOGPIXELSX` on the window’s device context, then use 96 DPI if necessary. Leave the game process’s DPI mode unchanged.
- **Opacity (1.0.2).** The Hub applies panel opacity to native child windows and web pages. Embedded pages need no additional adjustment. Separate plugin windows keep their own opacity.
- **Session restore (1.0.1).** The Hub remembers the last page by registration ID. Keep that ID stable across upgrades and renames. The Hub may create your page the first time the player opens the panel, so initialize everything your callbacks need before registering. For a separate window, the Hub restores the entry and waits for a click before calling `open_window`. Your plugin saves and restores its own internal state.

## Choose a page type

| Interface | Example |
| --- | --- |
| Toggles, sliders and buttons | [Built-in controls](controls.cpp) |
| A custom native page | [Win32 child window](example.cpp) |
| An existing window | [Open an existing window](#open-an-existing-window) |
| HTML, CSS, JavaScript or a static Vue or React build | [Web integration](WEB_INTEGRATION.en.md) · [Native example](web.cpp) |

The first three options use [WorldPluginHub.h](WorldPluginHub.h). Existing v1 plugin DLLs remain compatible. Web pages use [WorldPluginHubWeb.h](WorldPluginHubWeb.h). All four share the plugin list, ID namespace, search and unregistration lifecycle. Since 0.3.1, web pages can [allow unloading when safe](WEB_INTEGRATION.en.md#unload-idle-pages).

## Follow the Hub language

Version 1.0.4 adds an optional language extension. Use [WorldPluginHubLanguage.h](WorldPluginHubLanguage.h) to detect it at runtime so your plugin can also run with older versions. After a successful native or web registration, bind the handle you already received. The native and Web ABI v1 structures stay unchanged.

```cpp
#include "WorldPluginHubLanguage.h"

// Only the Hub UI thread accesses this variable.
// Send updates to a separate window thread through your own queue.
static bool hubEnglish;
static void WINAPI changedLanguage(WphHandle, uint32_t lang, HWND page, void*) {
    hubEnglish = lang == WPH_LANG_EN;
    if (page) SetDlgItemTextW(page, 1, hubEnglish ? L"Enable" : L"启用");
}

WphResult followHub(WphHandle registered) {
    const auto *api = WphFindLanguageApiV1();
    if (!api) return WPH_NOT_READY;
    WphLocalizationV1 labels{};
    labels.size = sizeof(labels);
    labels.abi = WPH_LANGUAGE_ABI_V1;
    labels.name_zh = L"观测手记";
    labels.name_en = L"Field notes";
    labels.on_change = changedLanguage;
    return api->bind(registered, &labels);
}
```

- **Keep standalone preferences.** Hide your language button only after registration succeeds and `bind` returns `WPH_OK`. Keep your own controls when the Hub is absent, lacks the extension or rejects the binding. Restore them after successful unregistration. Leave the saved standalone preference intact. Translate your own UI while preserving user input, internal IDs, resource names and configuration keys.
- **Read the current language.** Call `get_language()` from any thread. It returns `WPH_LANG_ZH`, `WPH_LANG_EN` or `WPH_LANG_NONE` while the Hub is unavailable. Reading a language does not establish a binding. If `bind` returns `WPH_BUSY`, keep the registration handle and retry only the binding.
- **Localize the entry.** Names and descriptions are optional UTF-16 strings of up to 128 and 256 code units respectively. The Hub copies them and uses the original registration text for null or empty values. It updates the plugin list, sidebar, title and separate-window description. Search accepts either language’s name or the plugin ID.
- **Handle the initial callback.** When supplied, `on_change` runs on the Hub UI thread before `bind` returns. Each subsequent switch notifies all bound entries. The callback receives the handle, language, current native child page and original registration context. For an unmounted or inactive page, a separate window or a web page, `page` is `NULL`. Use a non-null `HWND` only during the callback.
- **Preserve edits.** Cache the language for the next page creation. On an active page, update labels and layout in place, then repaint. Keep input, scroll position and selection. Queue cross-thread updates yourself. Never wait for the registering thread, unregister synchronously or let an exception escape the callback.
- **Replace or remove a binding.** Binding again replaces the previous binding. Call `bind(handle, nullptr)` to unsubscribe and restore the original name. Successful unregistration also removes the binding. Keep code and context alive until unregistration succeeds. When registering the same ID again, bind the new handle.

See the [native page](example.cpp), [form](controls.cpp) and [web language subscription](WEB_INTEGRATION.en.md#follow-the-hub-language) examples.

## Shortcuts and mouse input

Since 1.0.0, **Home** and **F9** each toggle the Hub by default. You can simply direct players to **Settings → Shortcuts**. To display exact key names or detect conflicts with preset shortcuts, read `nativePC/plugins/WorldPluginHub/settings.ini` occasionally from a worker thread after registration.

In the `[Hub]` section, `ToggleVK` and `ToggleVK2` are independent Windows virtual-key codes. A second value of 0 means only one shortcut is active. When supporting 0.3.1, treat a missing second key as single-key mode. If the first key is also missing on that version, use the old **F10** default. The Hub migrates these settings before exposing the registration API in 1.0.0. Treat the Hub configuration as read-only.

Check conflicts only for unmodified keys. Preserve existing key combinations. The Hub manages pointer focus, the startup reminder and the resize outline. Leave the game’s system cursor display count alone. Keep the page at its existing size while the user drags a border. On release, handle `WM_SIZE` using the actual client area. Also handle changes in scaling, maximization and sidebar width.

## Register and unload a native plugin

1. Add `WorldPluginHub.h` to your Windows x64 plugin. Use default Windows structure packing, `WINAPI` and fixed-width integers. You need no import library. Leave the Hub DLL out of your plugin package.
2. Call `WphFindApiV1()` from an existing worker thread or scheduled task, then call `register_plugin(&entry, &handle)` through the returned table. DLLs can load in either order. If the API is absent or returns `WPH_NOT_READY`, retry on a later low-frequency check. Defer registration or unregistration if it returns `WPH_BUSY`.
3. Save the handle on `WPH_OK`. If you want the Hub to manage the panel shortcut, disable the duplicate shortcut at this point. If the Hub is optional, retain your original entry point when it is absent.
4. During controlled shutdown, call `unregister_plugin(handle)` from your worker thread. Only after success may you free the context, unregister window classes and unload the DLL. Registration and unregistration are synchronous. Run both outside the loader lock. At process exit, Windows reclaims process resources.

### Built-in controls

For toggles, sliders and buttons, start with [controls.cpp](controls.cpp). Include `WorldPluginHub.h`, `WorldPluginHubControls.h` and the example’s `WorldPluginHubLanguage.h`. Build for Windows x64 with C++17 or later, UTF-8 source files, `UNICODE` and `_UNICODE`. Link `user32.lib`, `gdi32.lib` and `comctl32.lib`.

1. Describe the options with an array of `wph::Field`. A `Toggle` uses 0 or 1. A `Slider` takes an initial value, minimum and maximum. An `Action` fires on click. Keep initial values within range.
2. Construct a `wph::Form` with your plugin’s `HINSTANCE`, a unique window class name, the array, field count, callback and optional user pointer. Each page accepts 1–1024 rows. Point `entry.context` at the form and set `entry.create_page = wph::createForm`.
3. The form updates the field before calling your callback on the Hub UI thread. It passes the zero-based field index, value and user pointer. Expect multiple calls while dragging a slider. Persist any settings that must survive a game restart.
4. Keep the form, array, names and callback code valid from registration through successful unregistration. Then release your window class with `UnregisterClassW`. The example uses `ControlsStart` and `ControlsStop` for registration and cleanup.

### Custom embedded page

[example.cpp](example.cpp) uses `WorldPluginHub.h` and `WorldPluginHubLanguage.h`. Call `ExampleTryRegister(pluginModule)` and `ExampleStop()` from your plugin lifecycle. The example plugin creates and manages its own interactive checkbox.

- Set `create_page`. When the user selects your plugin, the Hub calls it on its UI thread with a dedicated parent window and your registration `context`.
- On the calling thread, create and return a direct `WS_CHILD` of that parent. For keyboard navigation, give the page `WS_EX_CONTROLPARENT` and interactive controls `WS_TABSTOP`.
- The Hub sizes your page to fill the content area. Lay out controls on `WM_SIZE` and read the scale with `GetDpiForWindow` where available. Keep edits in your plugin’s data model. Free control-specific resources when the page is destroyed.
- Hiding the Hub normally keeps the native page alive. Switching pages, returning to the list or unregistering destroys it. Selecting the plugin again creates a new page. If creation fails, return `NULL`. The Hub clears the failed container and offers a retry.

Collapsing the sidebar, expanding search and resizing the panel all change the available space. Use the parent’s actual client area. If **Remember the last page across sessions** is off, reopening the Hub returns to the list and discards the old page.

### Open an existing window

Set `open_window` to keep your current window and renderer. When the player selects **Open window**, the Hub hides and invokes your callback. Define and handle the message in your plugin.

```cpp
#include "WorldPluginHub.h"

constexpr UINT OpenMyPanel = WM_APP + 8;

BOOL WINAPI openPanel(HWND game, void* context) {
    HWND controller = static_cast<HWND>(context);
    return PostMessageW(controller, OpenMyPanel, 0, reinterpret_cast<LPARAM>(game));
}

WphPluginV1 makeEntry(HWND controllerWindow) {
    WphPluginV1 entry{};
    entry.size = sizeof(entry);
    entry.id = "my-mod.panel";
    entry.name = L"My plugin";
    entry.version = L"1.0.0";
    entry.description = L"Open the plugin settings window.";
    entry.context = controllerWindow;
    entry.open_window = openPanel;
    return entry;
}
```

Pass your controller window to `makeEntry` and use the returned descriptor with `register_plugin`. On receiving the message, show your existing panel and bring it to the foreground. Repeated requests should work. Return `TRUE` when the callback accepts the request. Returning `FALSE` takes the user back to the entry and offers a retry.

## API contract

The native query function is `WorldPluginHub_GetApi(uint32_t abi)`. The helper `WphFindApiV1()` looks up the module and export, then validates the ABI version and table size. Unknown ABIs return a null pointer. The Hub lives for the duration of the game process.

| Field | Contract |
| --- | --- |
| `id` | A unique, stable ID of 1–96 ASCII characters. Use lowercase letters, digits, periods, underscores and hyphens. |
| `name` | Required. Up to 128 UTF-16 code units. Chinese text is supported. |
| `version` and `description` | Optional. Up to 48 and 256 UTF-16 code units respectively. Separate-window entries display the description. |
| `context` | Your plugin owns it until unregistration succeeds. The Hub copies descriptor strings during registration. |
| `create_page` or `open_window` | Provide exactly one. Both run on the Hub UI thread. Return promptly and queue expensive work or game-thread operations in your plugin. |

The Hub generates numbering, selection highlights, separate-window indicators and compact labels from the name and ID. It distinguishes duplicate names by ID. List numbers may change when plugins are added, removed or reordered. Use the ID as the stable identifier. Cover art, icons and a separate English name are optional.

Synchronous window messages, page creation and destruction, form callbacks and web messages can all cause nested calls. Never block these paths waiting for another thread to unregister. Stop and drain any separate windows, threads, timers and external hooks that your plugin owns. After successful unregistration, the Hub will no longer call the entry.

Rebuild with the updated controls header to support scroll positions beyond 65,535 pixels on long forms and recreate fonts when DPI changes.

Only one concurrent registration of a given ID can succeed. A failed call sets its output handle to zero. Use a fresh output variable and keep the previously successful handle for unregistration. Avoid holding locks that UI callbacks need. To change registration during a callback or page teardown, queue the operation on your worker thread. Native plugins share the game process and are responsible for memory safety in their window procedures and callbacks.

| Result | Action |
| --- | --- |
| `WPH_OK` | The operation succeeded. |
| `WPH_NOT_READY` | The Hub is starting. Retry later. |
| `WPH_INVALID` | Check the descriptor size, strings, callback combination and handle. |
| `WPH_DUPLICATE_ID` | Check for a duplicate registration or an ID collision. |
| `WPH_NOT_FOUND` | The handle is no longer valid. |
| `WPH_BUSY` | A plugin callback or page teardown is in progress. Queue a retry. |
| `WPH_ERROR` | The Hub could not complete the operation. |

## License

Copyright (c) 2026 明月别枝(moon)

The SDK headers, examples and original documentation are licensed under GPL-3.0-only (GNU General Public License version 3 only). The distribution includes the full license in `LICENSE.txt`.
