[简体中文](网页接入.md) · **English**　|　[Integration guide](INTEGRATION.en.md)

# World Plugin Hub 1.0.4 · Web integration

A web plugin needs one native registration and a set of local static files. You control the page’s colors, layout and interactions. The Hub draws the plugin list, sidebar, title and shortcut bar. It manages the page container, WebView2, sizing, focus and message routing.

The Hub applies opacity to the entire panel, including your web page. Use your normal colors in CSS to avoid applying the same opacity twice.

Keep the page ID stable across releases. The first time a player opens the Hub after restarting the game, it may open your page directly. Initialize each new document from scratch and restore state from the native plugin after every `ready` message. Handles, page generations and pending replies expire with the game process.

## Follow the Hub language

Use the [language extension](INTEGRATION.en.md#follow-the-hub-language) to bind translated names to the web registration handle. For text inside the page, subscribe through [bridge.js](web/bridge.js). See [app.js](web/app.js) for a complete example.

```js
const unsubscribe = wph.onLanguageChange?.(lang => {
  document.documentElement.lang = lang === "en" ? "en" : "zh-CN";
  document.querySelector("form button").textContent = lang === "en" ? "Save note" : "保存手记";
});
// Call unsubscribe?.() when the component unmounts.
```

- For two-way communication, keep `WPH_WEB_MESSAGES` and your existing message callback. The bridge requests the current language from the local document. Initially, `wph.language` is `null`. It becomes `zh` or `en` when a valid notification arrives. Subscribers receive the initial value and subsequent changes. Late subscribers immediately receive the current value.
- Hide the page’s own language control only after receiving a valid language. Preserve the plugin’s own selection on older versions of the Hub, in standalone mode and on display-only pages without messaging permission.
- Language notifications travel separately from application messages. Web pages cannot set the global language. The bridge sends `wph-lang:listen` and the Hub replies only to the verified current document. No additional permissions or network requests are necessary.
- A language switch leaves the document, draft and unload permission intact. Update the text in place. When the Hub recreates the page, subscribe again and restore data as usual.

## Runtime capabilities and troubleshooting

The WebView2 SDK version used to build the Hub identifies a development dependency. The Hub starts WebView2 on demand when a web entry opens. It checks the interfaces available at runtime and the result of each security setting before allowing the page to load. Use the latest Evergreen x64 runtime where possible. Even after registration succeeds, wait for the page’s `ready` message.

- **Required protections.** The Hub uses `ICoreWebView2_22` for [request filtering across all source kinds](https://learn.microsoft.com/en-us/microsoft-edge/webview2/reference/win32/icorewebview2_22), `ICoreWebView2Controller4` to restrict external drops and `ICoreWebView2Settings4` to control password saving and autofill. Older request filters cover fewer sources. If a required protection is unavailable, the Hub blocks the page before navigation and offers a retry.
- **Diagnostics.** Check `runtime.log` for the loaded version, failing stage and HRESULT. The Hub prompts the player to update WebView2 Runtime only when querying a required interface returns `E_NOINTERFACE` (`0x80004002`). Other security configuration failures also block loading. Use the logged stage to investigate. Entries marked `optional` affect memory optimization. If environment or controller creation fails, check the runtime installation and data directory permissions first.
- **Frontend compatibility.** Detect features and provide fallbacks for newer JavaScript and CSS. Target the Chromium versions you have tested. Bundle scripts, fonts and static assets with the plugin. Avoid remote resources, dynamic code execution, workers and iframes. The native DLL runs in the game process, so players still need to trust its author.

## Run the Field notes example

1. Add `WorldPluginHub.h`, `WorldPluginHubWeb.h`, `WorldPluginHubLanguage.h` and [web.cpp](web.cpp) to your x64 DLL project. Use C++17, UTF-8, `UNICODE`, `_UNICODE` and default Windows structure packing. The Hub supplies WebView2 integration. Your plugin does not need to link the WebView2 SDK or distribute its loader.
2. Copy the entire [web folder](web/index.html) beside the plugin DLL. Preserve the relative paths of all four files. For distribution, use a plugin-specific directory such as `MyPlugin/ui`, update `root` in `WebStart` and replace the example ID, name and version.
3. Call `WebStart(pluginModule)` on a worker thread after the DLL has loaded. Retry later on `WPH_NOT_READY` or `WPH_BUSY`. Open the Hub with **Home**, **F9** or the player’s shortcut. Choose **Field notes** (网页手记), type a note and click **Save note**. Switch to **Settings** and back. The plugin keeps the saved note in memory for this game session. Opening the HTML file directly shows a prompt to use the Hub.
4. Stop your plugin’s own tasks before unloading. Call `WebStop()` on a worker thread. Only after it succeeds may you release the context and unload the DLL. Never register, unregister or wait for another thread inside `DllMain`.

## Web API

`WphFindWebApiV1()` resolves the separate `WorldPluginHub_GetWebApi(1)` export and validates the table size and ABI. If the export is missing, as on 0.1.0 or 0.2.0, fall back to a native entry or your original UI. The table returned by `WorldPluginHub_GetApi(1)` remains unchanged.

| `WphWebPageV1` field | Requirement |
| --- | --- |
| `size` and `abi` | Set to `sizeof(WphWebPageV1)` and `WPH_WEB_ABI_V1` respectively. |
| `id`, `name` and `version` | Follow the [native API contract](INTEGRATION.en.md#api-contract). IDs must be unique across all entry types. |
| `root` | Absolute UTF-16 directory path on a local fixed drive, up to 2,048 code units. Place `index.html` at the root. |
| `permissions` and `on_message` | Use `0` and `NULL` for a static page. For messaging, set `WPH_WEB_MESSAGES` and provide a callback. The Hub rejects other combinations. |
| `context` | Keep it valid until unregistration succeeds. The Hub copies descriptor strings during registration. |

A successful `register_page` adds the entry to the plugin list. The Hub reads files, starts the environment and creates the controller asynchronously when the page first opens. A missing runtime, missing files, startup timeout or browser process failure produces a message and a retry option on that page. See `nativePC/plugins/WorldPluginHub/runtime.log` in the game folder for details.

The Hub keeps at most one web page active. Switching away, unregistering or retrying invalidates the previous page. Each mount gets a new random HTTPS origin, so `localStorage` alone cannot preserve state. Keep the data in your plugin and provide the initial state after the document sends `ready`.

## Unload idle pages

**Sleep.** About 1.5 seconds after the Hub is hidden, it requests suspension asynchronously. On success, the runtime manages its memory target. If suspension is unavailable or denied, the Hub tries to lower the memory target separately. The unloading rules stay the same if neither optimization is available. JavaScript timers can pause during suspension. The Hub retains pending replies in a bounded queue and resumes delivery when the page wakes. Keep ongoing work and game functionality in the native plugin.

**Opt in to unloading.** By default, the Hub keeps older pages and pages that have given no permission. A messaging-enabled page can use [bridge.js](web/bridge.js) to confirm that the plugin can reconstruct it. Permission starts off for every new page generation and applies only to that generation. The C ABI stays unchanged.

```js
const editor = document.querySelector("#note");
// The native state has loaded. No edits or operations are pending.
wph.setCanUnload(true);
editor.addEventListener("beforeinput", () => wph.setCanUnload(false));
// Revoke permission before editing, entering a view you cannot restore,
// or starting asynchronous work. Grant it again only after the native
// plugin confirms the save and you can rebuild the entire page.
```

The [Field notes example](web/app.js) shows the full sequence. Wait for the save acknowledgment before granting permission. Preserve any routes, selections and form values that need to survive a reload. Older versions of the Hub ignore lifecycle notifications from newer bridge scripts. Use the public bridge methods. Internal control messages may change.

| What happens | Effect on your page |
| --- | --- |
| The Hub stays hidden for 10 seconds and your page has granted permission | The Hub destroys the page and releases its resource snapshot. Reopening reuses the registration handle but assigns a new generation and origin. Old replies expire. Wait for the new `ready` before sending state. |
| The player enables **Unload all web pages after 10 seconds in the background** | The Hub unloads the page at the timeout regardless of permission. |
| The player disables **Remember the last page across sessions** | Hiding the Hub closes the web page immediately. |
| The player switches pages or your plugin unregisters | The Hub closes the web page. Keep critical data outside JavaScript memory. |

For background behavior, see Microsoft’s [WebView2 performance guidance](https://learn.microsoft.com/en-us/microsoft-edge/webview2/concepts/performance) and [TrySuspend and Resume](https://learn.microsoft.com/en-us/microsoft-edge/webview2/reference/win32/icorewebview2_3).

## Two-way messages

Use [bridge.js](web/bridge.js). Install listeners before notifying the plugin. Put all JavaScript in local external script files.

```js
const off = wph.onMessage((name, value) => {
  if (name === "state") document.querySelector("output").textContent = value;
});
wph.send("ready");
wph.send("save", "New note");
// Call off() when the component unmounts.
```

This minimal native callback handles only `ready`. See [web.cpp](web.cpp) for the `save` handler and the state acknowledgment.

```cpp
#include "WorldPluginHubWeb.h"

void WINAPI receive(WphHandle h, uint64_t generation,
                    const char* name, const char* value, void* context) {
    if (strcmp(name, "ready") != 0 || *value) return;
    if (auto api = WphFindWebApiV1()) {
        auto result = api->post(h, generation, "state", "Connected");
        // WPH_NOT_FOUND means the active page changed. Discard this result.
        (void)result;
    }
}
```

- **Format.** Event names contain 1–48 ASCII letters, digits or characters from `._-`. Values are UTF-8 text up to 16,384 bytes with no NUL. For structured data, use `JSON.stringify` and a matching parser. Validate fields and ranges on both sides. The wire format is one string, `wph1:name:encodeURIComponent(value)`. The native side receives decoded UTF-8.
- **Threading.** `on_message` runs on the Hub UI thread. Its strings are valid only during the callback. Copy arguments before queuing expensive work or game-thread operations. Keep the UI responsive and avoid nested event loops.
- **Replies.** You can call `post(handle, generation, name, value)` from a worker thread. Always use both identifiers from the original request. Each direction has room for 64 messages. A full reply queue returns `WPH_BUSY`. An expired generation or closed page returns `WPH_NOT_FOUND`. `WPH_OK` confirms queuing only. If the page closes before delivery, the reply is discarded. Excess messages from the web page can also be dropped. Coalesce frequent updates such as slider movements.
- **Validation.** Accept only events your plugin explicitly supports. Avoid passing page input directly to paths, commands or arbitrary game operations. Never pass untrusted text to `innerHTML` or `eval`. The native DLL shares the game process and must come from a trusted author.

## Vue, React and static assets

For Vite, set `base: "./"` and copy the contents of `dist` into `root` so `index.html` is at the top level. Use `createWebHashHistory` with Vue Router or `HashRouter` with React Router. Load `bridge.js` locally before the application or bundle it with the app. Remove listeners when components unmount.

Disable features that depend on a remote CDN, a development server or dynamic code execution. Use CSS media queries to accommodate sidebar changes, window resizing and display scaling.

- **Resource snapshot.** The Hub reads a fresh snapshot in the background on each mount. Relative paths are case-sensitive. Use only ASCII letters, digits and `_-.@/`. The maximum path length is 512 characters. The limit is 512 files and directories combined, with a maximum traversal depth of 12. Each file can be up to 8 MiB and the snapshot can total up to 32 MiB. Symbolic links, hard links, directory junctions and network drives are prohibited. Put only files the page may access under `root`.
- **File types.** The Hub serves `html`, `css`, `js`, `mjs`, `json`, `png`, `jpg`, `jpeg`, `webp`, `gif`, `svg`, `ico`, `woff`, `woff2` and `ttf`. Use relative URLs. You can read same-origin static JSON with `fetch`. Other file types are unavailable to the browser.
- **Requests and navigation.** The Hub intercepts resource requests and serves only `GET` requests for files in the current snapshot. It restricts external navigation, subframes, new windows, downloads, external protocols, browser permissions and host objects.
- **Content Security Policy.** Local scripts, local and inline styles, local fonts, same-origin images and `data:` images are allowed. Inline scripts, workers and form navigation are blocked. Call `preventDefault()` in the `submit` handler and use the message bridge.
- **WebView2.** Page display and COM callbacks follow Microsoft’s [threading model](https://learn.microsoft.com/en-us/microsoft-edge/webview2/concepts/threading-model) and [security guidance](https://learn.microsoft.com/en-us/microsoft-edge/webview2/concepts/security).
