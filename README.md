# 怪物猎人：世界／冰原 - World Plugin Hub

按 **Home** 或 **F9** 打开平台，在侧栏切换已接入的功能插件。每个插件都能保留自己的界面和操作习惯，玩家只需要记住一组开关键。

**正式版 1.0.4**　[下载玩家安装包](https://github.com/moon135246/WorldPluginHub/releases/download/v1.0.4/WorldPluginHub-v1.0.4.zip) · [所有版本](https://github.com/moon135246/WorldPluginHub/releases) · [更新日志](CHANGELOG.md) · [开发者接入](sdk/接入指南.md)

**中文 / English**　点击右上角的 **English** 或 **中文**，即可切换平台和已适配插件的语言。重启后保留选择。未适配的插件继续显示原文。

Press **Home** or **F9**, then select **English** next to the close button. The Hub and supported plugins switch together. [English preview](docs/images/home-en.png)

想透过面板查看游戏画面时，打开「平台设置 → 工作区」，拖动[面板不透明度](使用说明.md#调整面板不透明度)滑块。可在 50%–100% 之间实时调节，松手自动保存。

重启游戏后，按一次唤起键就能回到上次的插件页面。窗口大小、位置和最大化状态也会保留。[查看恢复设置](使用说明.md#重启游戏后继续使用)

![雾中星引主题的插件目录，左侧是搜索和插件入口，右侧是白龙与星链](docs/images/home.png)

> 图中是 SDK 的演示插件。安装包只提供平台，实际目录由你安装的兼容插件决定。

## 使用方法（MOD 用户）

### 1. 安装

1. 在 Windows x64 的 Steam 版《怪物猎人：世界／冰原》中安装适配当前游戏版本的 [Stracker’s Loader](https://www.nexusmods.com/monsterhunterworld/mods/1982)，确认已启用插件加载。
2. 退出游戏，下载 [WorldPluginHub-v1.0.4.zip](https://github.com/moon135246/WorldPluginHub/releases/download/v1.0.4/WorldPluginHub-v1.0.4.zip)。解压后将 `nativePC` 合并到游戏根目录，与 `MonsterHunterWorld.exe` 放在同一层。
3. 确认文件路径为 `nativePC/plugins/WorldPluginHub.dll`。启动游戏，左上角会短暂显示当前快捷键。
4. 按 **Home** 或 **F9** 打开平台，首次使用时在目录中点击插件名称。按 **Esc** 或任一唤起键收起平台，返回游戏。

![启动时的快捷键提示](docs/images/startup.png)

玩家只需要安装包。GitHub 自动生成的 `Source code` 是源码，SDK 和 Codex 技能包供插件作者使用。使用网页插件时才需要 [Microsoft Edge WebView2 Runtime](https://developer.microsoft.com/en-us/microsoft-edge/webview2/)，常规原生页面无需启动浏览器。

### 2. 切换插件与设置

| 操作 | 方法 |
| --- | --- |
| 切换语言 | 在首页、设置或任意插件页点击关闭键左侧的语言按钮。按钮显示可切换到的语言。 |
| 查找插件 | 在目录按 `/`，输入名称或 ID，按回车打开首个结果。 |
| 快速切页 | 点击侧栏，或用方向键选择后按回车。标有 ↗ 的入口会打开插件自己的窗口。 |
| 改键 | 打开「平台设置」，点击键名后按下新键。按 Esc 取消。点击第二个键旁的 × 可只保留一个键。 |
| 多留些空间 | 收起侧栏，或在设置里调整插件页外边距。拖动窗口边缘可预览尺寸，松手应用。 |
| 调整不透明度 | 默认 100%。选中滑块后，用方向键每次微调 1%。点击「恢复 100%」还原。 |
| 记住页面 | 开启「再次唤起时返回上次页面」，重新打开会回到之前的页面。1.0.1 起重启游戏也能恢复。 |
| 记住窗口 | 1.0.1 起自动保存尺寸、相对位置和最大化状态。关闭页面恢复后仍记住窗口。 |

<details>
<summary>查看平台设置和网页插件示例</summary>

![平台设置，可调整双键、侧栏、面板不透明度和网页释放选项](docs/images/settings.png)

![网页手记示例通过 Hub 与原生插件交换数据](docs/images/web.png)

</details>

### 3. 常见问题

**为什么目录是空的？**

Hub 显示主动注册的入口。单独安装时出现「暂无接入插件」是正常的。请确认功能插件的版本已支持 World Plugin Hub。无需把所有 DLL 放入 Hub 子目录。

**按键没有反应怎么办？**

先确认游戏窗口在前台，再检查 `nativePC/plugins/WorldPluginHub/runtime.log` 是否有 `Ready; ABI 1`。旧版默认 F10 会迁移到 Home 和 F9，其他旧版自定义单键会保留。忘记按键时可退出游戏，在 `WorldPluginHub/settings.ini` 的 `[Hub]` 下将 `ToggleVK` 和 `ToggleVK2` 分别改成 36 和 120。

**收起平台后，网页还占内存吗？**

Hub 只在首次打开网页插件时加载 WebView2，同时只保留一个活动网页。默认收起后会尝试休眠。插件确认状态能恢复后，隐藏满 10 秒可以释放页面。若启用强制释放，未保存的内容可能丢失。切换插件前也请先保存。

**如何升级和卸载？**

退出游戏后合并新版安装包即可升级。安装包不含个人设置。卸载时移除 `WorldPluginHub.dll`，可保留同名目录中的 `settings.ini`。插件自己的数据由各插件管理。详见[使用说明](使用说明.md)。

## 使用方法（MOD 作者）

下载 [SDK v1](https://github.com/moon135246/WorldPluginHub/releases/download/v1.0.4/WorldPluginHub-SDK-v1.0.4.zip)，从适合现有界面的例子开始。Hub 提供原生 ABI v1 和独立的 Web ABI v1，插件在自己的游戏内 x64 模块中注册。

要跟随平台切换中英文，请用 [Language ABI v1](sdk/WorldPluginHubLanguage.h) 绑定已有注册句柄，提供翻译并更新当前页面。托管网页还可[订阅语言通知](sdk/网页接入.md)。旧版 Hub 或独立运行时保留插件自己的语言选择。

| 现有界面 | 建议接入方式 |
| --- | --- |
| 设置项以开关、滑条和按钮为主 | [通用表单](sdk/controls.cpp) |
| 希望把原生界面嵌入平台 | [Win32 子窗口](sdk/example.cpp) |
| 已有独立窗口或覆盖层 | [唤起原窗口](sdk/接入指南.md#打开插件原有窗口) |
| HTML、CSS、JavaScript 或构建后的 Vue、React 页面 | [网页接入与自动释放](sdk/网页接入.md) · [原生端](sdk/web.cpp) · [网页端](sdk/web) |

先阅读[接入指南](sdk/接入指南.md)。注册成功后再停用重复的面板快捷键。网页插件由 Hub 托管浏览器，原生端应在每次重新挂载后恢复状态。确认整页可以重建时，再通过 `wph.setCanUnload(true)` 允许自动释放。

使用 Codex 时，也可以下载[接入技能包](https://github.com/moon135246/WorldPluginHub/releases/download/v1.0.4/WorldPluginHub-Codex-Skill-v1.0.4.zip)，将 `world-plugin-hub` 文件夹放入 Codex 的用户技能目录。在目标插件工作区新建任务，输入“`$world-plugin-hub 请把当前插件接入 World Plugin Hub，保留现有功能并验证状态恢复。`”

## 文件校验

下载后可在 PowerShell 中运行 `Get-FileHash .\WorldPluginHub-v1.0.4.zip -Algorithm SHA256`，将输出与 [SHA256SUMS-v1.0.4.txt](https://github.com/moon135246/WorldPluginHub/releases/download/v1.0.4/SHA256SUMS-v1.0.4.txt) 中同名文件的值对照。已安装文件可查[逐项校验表](发布/SHA256.txt)。

## 更新日志

[1.0.4](CHANGELOG.md) 新增中英切换、语言记忆和可选的插件语言接口。原生与 Web ABI v1 和网页自动释放规则保持兼容。各版本的安装包与 SHA-256 校验文件见 [Releases](https://github.com/moon135246/WorldPluginHub/releases)。

## 致谢

- [Monkeysama / REFF](https://github.com/Monkeysama/REFF) 提供了统一插件面板与独立页面的设计参考。
- [Boninall / ArkUI](https://steamcommunity.com/sharedfiles/filedetails/?id=3835187613) 的白雾测绘风格为「雾中星引」提供了视觉灵感。
- 感谢 Stracker’s Loader、Microsoft WebView2 及参与测试和插件接入的作者。

## 开发与反馈

[构建与打包](docs/BUILD.md) · [验证范围](docs/VALIDATION.md) · [问题反馈](https://github.com/moon135246/WorldPluginHub/issues/new/choose) · [第三方署名](THIRD_PARTY_NOTICES.md)

原创代码与原创文档采用 [GPL-3.0-only](LICENSE)（仅限 GNU GPL 第 3 版）。插画、截图中的美术资源和第三方组件另计，详见[许可范围](LICENSE_STATUS.md)。
