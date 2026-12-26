[简体中文](README.md) · **English**　|　[User guide](USER_GUIDE.en.md)

# World Plugin Hub for Monster Hunter: World and Iceborne

Press **Home** or **F9** to open the Hub, then pick a plugin from the sidebar. Compatible plugins can keep their own interfaces while sharing one set of shortcuts.

**Version 1.0.4** · [Download for players](https://github.com/moon135246/WorldPluginHub/releases/download/v1.0.4/WorldPluginHub-v1.0.4.zip) · [All releases](https://github.com/moon135246/WorldPluginHub/releases) · [Changelog](CHANGELOG.md) · [For plugin authors](#for-plugin-authors)

**Switch to English** by clicking **English** next to the close button in the upper right. The Hub remembers your choice. Plugins that support language switching follow the Hub. Other plugins keep their original text.

To see the game through the panel, go to **Settings → Workspace** and adjust [Panel opacity](USER_GUIDE.en.md#panel-opacity) from 50% to 100%. Release the slider to save.

The Hub can [reopen your last page](USER_GUIDE.en.md#resume-where-you-left-off) even after you restart the game. It also remembers the window size, position and maximized state.

![The English plugin list with search on the left and a white dragon and blue stars on the right](docs/images/home-en.png)

> The screenshot shows SDK examples. The player download contains the Hub itself. Install compatible plugins separately to populate the list.

## For players

### Install the Hub

1. On the Steam version of Monster Hunter: World or Iceborne for 64-bit Windows, install [Stracker’s Loader](https://www.nexusmods.com/monsterhunterworld/mods/1982) for your game version. Make sure plugin loading is enabled.
2. Close the game. Download [WorldPluginHub-v1.0.4.zip](https://github.com/moon135246/WorldPluginHub/releases/download/v1.0.4/WorldPluginHub-v1.0.4.zip) and extract it. Merge `nativePC` into the game folder so it sits alongside `MonsterHunterWorld.exe`.
3. Check that `nativePC/plugins/WorldPluginHub.dll` exists. Start the game. A brief reminder in the upper left shows your shortcuts.
4. Press **Home** or **F9**. Select **English**, then click a plugin name. Press **Esc** or either shortcut to return to the game.

For a standard installation, download only the player ZIP. GitHub’s **Source code** archives, the SDK and the Codex skill are for developers. Only web plugins require [Microsoft Edge WebView2 Runtime](https://developer.microsoft.com/en-us/microsoft-edge/webview2/#download-section).

### Navigate and customize

| Task | How |
| --- | --- |
| Change language | Click **English** or **中文** next to the close button on any page. The button shows the language you can switch to. |
| Find a plugin | On the Plugins page, press **/**, type a name or ID, then press **Enter** to open the first result. |
| Switch pages | Click the sidebar or use the arrow keys and **Enter**. An arrow ↗ marks a plugin with its own window. |
| Change shortcuts | In **Settings**, click a key and press its replacement. Press **Esc** to cancel. Click **×** beside the second key to use just one. |
| Make more room | Collapse the sidebar or reduce **Plugin page margins**. Drag an edge to preview a new size and release to apply it. |
| Adjust opacity | Focus the slider and use the arrow keys for 1% steps. **Reset 100%** restores the default. |
| Reopen the last page | Turn on **Remember the last page across sessions**. Since 1.0.1, this also works after restarting the game. |
| Restore the window | The Hub saves size, relative position and maximized state automatically, even when page memory is off. |

<details>
<summary>View shortcut, workspace and web page settings</summary>

![Settings with both shortcuts, page memory, compact sidebar, margins, opacity and web page unloading](docs/images/settings-en.png)

</details>

### Common questions

**Why does the Hub say “No plugins yet”?**

Only plugins that register with the Hub appear here. Check that each plugin version supports World Plugin Hub and follow its installation instructions. There is no need to move every DLL into the Hub folder.

**Why won’t the shortcuts work?**

Bring the game to the foreground. Look for `Ready; ABI 1` in `nativePC/plugins/WorldPluginHub/runtime.log`. Upgrading from the old **F10** default switches to **Home** and **F9**. Other custom keys carry over as a single shortcut. If you have forgotten your keys, [restore the defaults](USER_GUIDE.en.md#restore-the-default-shortcuts).

**Does a hidden web page still use memory?**

The Hub starts WebView2 when you first open a web plugin and keeps at most one web page open. When hidden, the page can sleep. After 10 seconds it can unload if the plugin confirms that it can restore its state. Save your work before switching pages or forcing a page to unload. [How memory management works](USER_GUIDE.en.md#what-happens-when-you-hide-the-hub)

**How do I update or remove the Hub?**

Close the game and merge the new player ZIP into the game folder. The ZIP leaves your personal settings intact. To uninstall, remove `WorldPluginHub.dll`. You can keep `WorldPluginHub/settings.ini` for later. Individual plugins manage their own data. See the [user guide](USER_GUIDE.en.md) for details.

## For plugin authors

Download the [v1 SDK](https://github.com/moon135246/WorldPluginHub/releases/download/v1.0.4/WorldPluginHub-SDK-v1.0.4.zip). Register from your plugin’s in-game x64 module using the native ABI v1 or the separate Web ABI v1.

To follow the Hub language, bind your existing registration handle through [Language ABI v1](sdk/WorldPluginHubLanguage.h). Supply translations and refresh the current page when the language changes. Hosted pages can also [subscribe to language changes](sdk/WEB_INTEGRATION.en.md#follow-the-hub-language). Keep the plugin’s own language controls available when running independently or with an older Hub.

| Your interface | Starting point |
| --- | --- |
| Switches, sliders and buttons | [Built-in controls](sdk/controls.cpp) |
| A native page embedded in the Hub | [Win32 child window](sdk/example.cpp) |
| An existing window or overlay | [Open the existing window](sdk/INTEGRATION.en.md#open-an-existing-window) |
| HTML, CSS, JavaScript or a static Vue or React build | [Web integration and unloading](sdk/WEB_INTEGRATION.en.md) · [Native host](sdk/web.cpp) · [Web files](sdk/web) |

Read the [integration guide](sdk/INTEGRATION.en.md). Disable duplicate panel shortcuts only after registration succeeds. The Hub manages WebView2. Restore state from the native plugin whenever the web page mounts. Call `wph.setCanUnload(true)` only when the entire page can be rebuilt safely.

For Codex, download the [integration skill](https://github.com/moon135246/WorldPluginHub/releases/download/v1.0.4/WorldPluginHub-Codex-Skill-v1.0.4.zip). Place the `world-plugin-hub` folder in your user skills directory. In the plugin workspace, try this prompt.

> `$world-plugin-hub` Integrate this plugin with World Plugin Hub, preserve its existing features and verify state restoration.

## Verify the download

Run `Get-FileHash .\WorldPluginHub-v1.0.4.zip -Algorithm SHA256` in PowerShell. Compare the result with the matching entry in [SHA256SUMS-v1.0.4.txt](https://github.com/moon135246/WorldPluginHub/releases/download/v1.0.4/SHA256SUMS-v1.0.4.txt). To check installed files individually, use the [file manifest](发布/SHA256.txt).

## What’s new

[Version 1.0.4](CHANGELOG.md) adds Chinese and English language switching, saves your choice and provides an optional language API for plugins. Existing native and Web ABI v1 plugins remain compatible. Web page unloading rules are unchanged. [All releases and checksums](https://github.com/moon135246/WorldPluginHub/releases)

## Credits

- [Monkeysama / REFF](https://github.com/Monkeysama/REFF) inspired the shared panel and individual plugin pages.
- The white mist and cartographic details in [Boninall / ArkUI](https://steamcommunity.com/sharedfiles/filedetails/?id=3835187613) inspired the Hub’s visual theme.
- Thanks to the teams behind Stracker’s Loader and Microsoft WebView2, and to everyone who tested the Hub or integrated a plugin.

## Development and feedback

[Build and package](docs/BUILD.md) · [Test coverage](docs/VALIDATION.md) · [Report an issue](https://github.com/moon135246/WorldPluginHub/issues/new/choose) · [Third-party notices](THIRD_PARTY_NOTICES.md)

Original code and documentation are licensed under [GPL-3.0-only](LICENSE). Artwork, including artwork in screenshots, and third-party components have separate terms. See [license scope](LICENSE_STATUS.md).
