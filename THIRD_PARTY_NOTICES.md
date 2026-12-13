# 第三方署名与许可

## Microsoft Edge WebView2

构建使用 [Microsoft.Web.WebView2 1.0.3124.44](https://www.nuget.org/packages/Microsoft.Web.WebView2/1.0.3124.44)。Windows x64 版 WebView2 Loader 静态链接到 `WorldPluginHub.dll`。对应许可与通知随运行包提供。

- [WebView2 许可原文](licenses/WebView2-LICENSE.txt)
- [WebView2 第三方通知](licenses/WebView2-NOTICE.txt)

浏览器运行时由系统安装，安装包未包含 WebView2 Runtime。原生页面由 Windows 的 Direct2D、DirectWrite 和 Win32 控件绘制，使用本机字体，未附带字体文件。

## 加载器和设计参考

游戏内使用 Stracker’s Loader 加载原生插件。插件目录和切页方式参考 [REFF](https://github.com/Monkeysama/REFF)，视觉风格参考 [ArkUI](https://steamcommunity.com/sharedfiles/filedetails/?id=3835187613)。安装包不包含这些项目的程序或原始美术资源。

本项目为非官方 MOD 工具。游戏及相关名称与商标属于相应权利人。
