[简体中文](使用说明.md) · **English**

# World Plugin Hub 1.0.4 · User guide

World Plugin Hub brings compatible plugins for Monster Hunter: World and Iceborne into one panel. Press **Home** or **F9** to open it. Press **Esc** or either shortcut to return to the game. If you have installed only the Hub, the plugin list will say **No plugins yet**.

## Switch languages

The Hub starts in Chinese. Click **English** next to the close button in the upper right. Click **中文** to switch back. The button is available on the Plugins page, in Settings and on every plugin page.

The Hub remembers your choice in the `[Hub]` section of `settings.ini` as `Language=zh` or `Language=en`. Plugins that support this feature follow the Hub while hosted and can keep their own language preference when running independently. Other plugins keep their original text. The Hub leaves your preset names, notes and typed text unchanged.

## Install or update

1. Close the game. Install [Stracker’s Loader](https://www.nexusmods.com/monsterhunterworld/mods/1982) for your game version. In the game folder, check that `enablePluginLoader` is enabled in `loader-config.json`.
2. Extract the [player ZIP](https://github.com/moon135246/WorldPluginHub/releases/download/v1.0.4/WorldPluginHub-v1.0.4.zip). Merge its `nativePC` folder into the folder containing `MonsterHunterWorld.exe`. The main file is `nativePC/plugins/WorldPluginHub.dll`. The home page artwork and animations are built into the DLL. Upgrading keeps your settings.
3. Start the game. The shortcut reminder appears in the upper left. Press either key to open the Hub. If you used the old **F10** default, the Hub switches to **Home** and **F9**. Other custom shortcuts carry over as a single key. You can bind **F10** again in Settings.

## Shortcuts and startup reminder

- Press **Home** or **F9** individually. To change a shortcut, open **Settings → Shortcuts**, click the key you want to change and press its replacement. Press **Esc** to cancel.
- Choose two different keys. The Hub uses single keys without modifiers such as **Ctrl**, **Shift**, **Alt** or **Win**. Avoid keys you use for typing, game controls or other applications’ global shortcuts.
- Click **×** beside the second shortcut to keep only the first. Choose **Add key** to assign a second key again. **Reset** restores **Home** and **F9**.
- The reminder stays in the upper left for about nine seconds and ignores clicks. Opening the Hub dismisses it early. To hide it on future launches, turn off **Show a shortcut reminder at startup** in **Settings**.

## Find plugins and manage the window

- **Search.** On the Plugins page, scroll or click a plugin name. Press **/** to focus the search box, type a name or ID and press **Enter** to open the first result.
- **Switch pages.** Click another plugin in the sidebar. Click **Plugins** in the upper left to return to the full list. An arrow ↗ marks a plugin with a separate window. Select **Open window** to open it and hide the Hub.
- **Collapse the sidebar.** Click the arrow at the top of the sidebar. Compact mode shows the first two characters of each name, using numbers for duplicates. Hover to see the name and ID. Click the magnifying glass to expand search temporarily.
- **Adjust the workspace.** Under **Settings → Workspace**, choose whether to remember the last page, use the compact sidebar or change plugin page margins. Margins range from 0 to 32 logical pixels in steps of 4.
- **View the home page animation.** The white dragon floats and the stars slowly rotate. Move the pointer to see the mist shift. The animation stops when you leave the home page or hide the Hub.
- **Return to the game.** Clicking the game around the panel keeps the pointer visible and the panel focused. Press **Esc**, press either Hub shortcut or click the close button in the upper right to return control to the game.
- **Move or resize.** Drag an empty part of the title bar to move the panel. Drag an edge or corner to preview the new size with a blue outline. Release to apply it or press **Esc** during the drag to cancel. If exclusive fullscreen causes display issues, try borderless or windowed mode. The tested display configuration was 4K borderless mode with DirectX 12.

## Panel opacity

Go to **Settings → Workspace → Panel opacity**. Drag left to see more of the game through the panel. The slider runs from **50% to 100%** and starts at **100%**. Changes appear immediately and are saved when you release the slider. With the slider focused, use the left and right arrow keys for 1% steps. Choose **Reset 100%** to make the panel fully opaque.

The Plugins page, Settings and embedded pages share this value. The startup reminder and separate plugin windows keep their own appearance. Your choice survives a game restart.

To reset opacity manually, close the game. Open `nativePC/plugins/WorldPluginHub/settings.ini` and set `Opacity=100` under `[Hub]`. The Hub treats values below 50 as 50%.

## Resume where you left off

After you move or resize the window, the Hub saves its size and position relative to the game window. The next time you open it, the Hub accounts for the current display scaling and available screen space. It also remembers whether the window was maximized. Double-click the title bar to restore its previous size.

**Settings → Workspace → Remember the last page across sessions** is on by default. For example, if you quit on the Armor Variant Manager page, press **Home** or **F9** after restarting the game to return there. The Hub can also remember the Plugins page or Settings. Turn this option off to start on the Plugins page every time. The window size is saved either way.

- If the last plugin is still loading, the Hub shows the plugin list first. It can open the saved page once the plugin registers. If you start searching or pick another page, the Hub respects your choice. Removing a plugin leaves the other pages available.
- For a plugin with a separate window, the Hub restores its entry. Select **Open window** when you want to launch it. Web pages load when you open them.
- The Hub remembers the page. Each plugin manages its own tabs, scroll position and unsaved edits.
- To reset window placement, close the game and remove the `WindowPlacement` line from `[Hub]` in `settings.ini`. Remove `LastPage` to start on the Plugins page next time. When upgrading from a version without these features, move or resize the window and select a page to save your first preferences.

## Web plugins

Web plugins appear alongside native plugins. The Hub loads the plugin’s local files for you. You do not need to launch a browser or start a local server. If you use only native pages, the Hub never starts WebView2.

When you browse quickly with the arrow keys, the Hub waits about 150 milliseconds after you stop before opening the selected page. Click or press **Enter** to open it immediately.

Web pages require [Microsoft Edge WebView2 Runtime](https://developer.microsoft.com/microsoft-edge/webview2/#download-section). Install plugins only from authors you trust. If a web page fails, you can still open Settings and native pages.

### What happens when you hide the Hub

The Hub keeps at most one web page open, regardless of how many plugins are installed. **Save your work before switching pages.** Switching to the Plugins page, Settings or a native page closes the current web page. Each plugin decides how to handle unsaved changes.

These settings apply whether you hide the Hub with a shortcut or **Esc**.

- **After about 1.5 seconds**, the Hub tries to put the page to sleep. If that fails, it tries to lower the browser’s memory target. If neither option is available, the page stays loaded until it qualifies for unloading.
- **After 10 seconds**, the Hub unloads the page by default only if the plugin confirms it can restore the saved state. When you reopen it, the plugin reloads the page and restores its content.
- **Force unloading.** Enable **Unload all web pages after 10 seconds in the background** in **Settings** to apply the timeout even to older plugins. This is off by default. Save edits first because unsaved changes may be lost.
- **Page memory off.** If you turn off **Remember the last page across sessions**, hiding the Hub closes the web page immediately. The next time you open the Hub, you will see the plugin list.

A sleeping page can still use some browser memory. An unloaded page takes time to reload. The Hub does not manage the memory a plugin uses inside the game.

The WebView2 user data folder is `%LOCALAPPDATA%\WorldPluginHub\WebView2`. Close the game before clearing this folder.

## Settings and troubleshooting

Opening Settings does not query WebView2 or start a browser. The Hub logs the Windows build at startup and the WebView2 version once it creates a web environment. On systems missing newer DPI functions, the Hub uses a fallback for its own windows and leaves the game’s scaling mode unchanged.

### Web page errors

| Message or symptom | What to do |
| --- | --- |
| Microsoft Edge WebView2 Runtime was not found | Install [WebView2 Runtime (Evergreen x64)](https://developer.microsoft.com/microsoft-edge/webview2/#download-section), return to the page and click **Try again**. |
| WebView2 Runtime update required | The Hub blocked the page because required security features are missing. Follow the update steps below. |
| Security settings could not be applied | The page is blocked. Click **Try again**. If it still fails, report the failing step and HRESULT from the log. |
| WebView2 could not start or create a controller | Check that the cache folder is writable. Close any other test instance using the same folder and click **Try again**. |
| Missing plugin files or unsafe resource folder | Reinstall the affected plugin with its complete local resource folder and original directory structure. |

### Update WebView2 Runtime

If the Hub says **WebView2 Runtime update required**, update the **Microsoft Edge WebView2 Runtime** component. You can leave Windows and the Edge browser at their current versions.

1. Click **Copy Microsoft link** and paste it into your browser, or open [Microsoft’s download page](https://developer.microsoft.com/microsoft-edge/webview2/#download-section).
2. Close the game. Download and run the **Evergreen Standalone Installer (x64)**. Restart the game when installation finishes.
3. Evergreen normally [updates automatically](https://learn.microsoft.com/en-us/microsoft-edge/webview2/concepts/distribution). If the installer reports that the component is already installed, wait for the automatic update and restart the game. If your organization manages updates, contact your administrator.

Native pages work without WebView2. The Hub checks which features are available at runtime. The game, loader and individual plugins may have their own requirements.

### Find settings and logs

The Hub stores `settings.ini` and `runtime.log` in `nativePC/plugins/WorldPluginHub/`. A line containing `Ready; ABI 1` and `1.0.4` means the Hub is ready. When reporting an issue, include the log entries from around the time it occurred.

### Restore the default shortcuts

Close the game and open `nativePC/plugins/WorldPluginHub/settings.ini`. Find the existing `[Hub]` section and set `ToggleVK=36` and `ToggleVK2=120` to restore **Home** and **F9**. Set `ToggleVK2=0` to disable the second key. Older plugins that read only `ToggleVK` may display or check conflicts for the first key only.

## Uninstall

Close the game and remove `nativePC/plugins/WorldPluginHub.dll`. To remove settings and logs as well, delete the `WorldPluginHub` subfolder in `nativePC/plugins/`. Keep that folder if you plan to reuse your settings.

## For plugin authors

Use the [v1 SDK for 1.0.4](https://github.com/moon135246/WorldPluginHub/releases/download/v1.0.4/WorldPluginHub-SDK-v1.0.4.zip). You can register built-in controls, an embedded native page, an entry for a separate window or a hosted WebView2 page. Register from your own plugin. Players will see the entry when they install a compatible version of your plugin.
