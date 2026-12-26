# 构建与打包

## 环境

- Windows x64，Visual Studio 2022 或 Build Tools，安装 MSVC x64 C++ 工具、Windows SDK 和资源编译器。
- 在 PowerShell 7 中从仓库根目录执行以下命令。构建脚本会通过 `vswhere` 找到编译器。
- 首次构建从 NuGet 获取 `Microsoft.Web.WebView2 1.0.3124.44` 并核对 SHA-256。离线构建可以将该版本的原始 nupkg 文件复制到输出目录并命名为 `sdk.zip`。哈希见 [restore.ps1](../restore.ps1)。

## 构建

```powershell
$build = Join-Path (Get-Location) 'build/x64'
$dist = Join-Path (Get-Location) 'dist'
& ./build.cmd $build test
if ($LASTEXITCODE -ne 0) { throw '构建失败' }
(Get-Item (Join-Path $build 'WorldPluginHub.dll')).VersionInfo
```

去掉 `test` 参数只编译平台 DLL。运行时 DLL 内嵌首页插画和静态 WebView2 Loader，浏览器使用系统的 WebView2 Runtime。`VERSION` 指定平台版本，构建时生成 `wph_version.h`，同时用于资源版本、启动提示、设置页和运行日志。平台版本与 SDK 的 ABI 版本相互独立。

## 测试

详见[验证范围](VALIDATION.md)。测试宿主与游戏同名，请在游戏退出后，从独立构建目录运行，勿复制到游戏目录。`WorldPluginHub.Test.dll`、`Example.dll`、`Lifetime.dll` 和示例网页只用于开发测试。

`test` 还会生成 `WorldPluginHub.Fault.dll`，专用于隔离宿主的故障模拟。请将它与玩家 DLL 分开存放。只能在新建的独立测试目录中把它复制为 `WorldPluginHub.dll`，测试结束后不要将这个目录当作打包来源。打包脚本会检查测试标记。

## 打包

```powershell
& ./package.ps1 -BuildDir $build -OutputDir $dist
$version = (Get-Content -Raw ./VERSION).Trim()
Get-Content (Join-Path $dist "SHA256SUMS-v$version.txt")
```

更新版本时，先修改 [VERSION](../VERSION)，同步中英文 README、两份使用说明、更新日志、接入文档及技能。核对两个 README 的下载链接、版本号和语言入口。玩家包内的 `使用说明.md` 与 `USER_GUIDE.en.md` 同目录存放，解压后也应能互相跳转。SDK 包根目录同时提供中英文接入指南和网页接入文档。更新时同步四份文档，检查切换语言后能否打开对应指南和示例。若 SDK 文件改变，应一并更新 `skills/world-plugin-hub/assets/sdk` 中对应的副本。

打包脚本使用明确的文件清单，检查 DLL 版本、第三方许可和技能内置 SDK。写入后逐一回读 ZIP 条目比对 SHA-256。玩家包以 `nativePC/` 为根目录，SDK 包直接提供头文件、示例和接入说明，技能包以 `world-plugin-hub/` 为根目录。三个 ZIP 的摘要写入同一份 SHA256SUMS。

[安装文件校验表](../发布/SHA256.txt) 记录本次正式玩家包解压后各文件的 SHA-256。编译器、生成时间和换行符等差异可能影响本地构建的文件摘要。每次发布都要以最终分发包重新生成这份清单。

发布时从通过验证的提交建立 `v主版本.次版本.修订号` 标签。将三个 ZIP 与校验文件上传到对应的 GitHub Release，核对附件名称与摘要后再公开。GitHub 自动生成的源码包另列。
