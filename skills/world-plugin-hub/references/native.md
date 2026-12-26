# 原生接入

使用 [WorldPluginHub.h](../assets/sdk/WorldPluginHub.h) 的 `WphFindApiV1()` 查询 `WorldPluginHub_GetApi(1)`。初始化 `WphPluginV1 entry{}`，填写 `entry.size = sizeof(entry)`、ID、名称、可选版本、可选说明（最多 256 个 UTF-16 码元）和上下文。`create_page` 与 `open_window` 恰好选一个，调用 `api->register_plugin(&entry, &handle)`。Hub 会复制描述字符串，插件仍须持有上下文及回调地址。

## Controls · 标准表单

- C++17、UTF-8、`UNICODE` 与 `_UNICODE`，链接 user32、gdi32、comctl32。使用 [控件头](../assets/sdk/WorldPluginHubControls.h) 和 [示例](../assets/sdk/controls.cpp)。
- 用 `wph::Field` 数组声明 1–1024 行。`Toggle` 取 0 或 1，`Slider` 设置有效上下界和初值，`Action` 绑定原有操作。用插件自己的 HINSTANCE、全局唯一窗口类名、数组、数量、回调和用户指针创建 `wph::Form`。设 `entry.context = &form` 和 `entry.create_page = wph::createForm`。
- 表单、字段数组、指针指向的文本和回调保持有效到注销成功。字段会先被更新，再以从零开始的行号调用 `changed`。在 UI 线程取值并投递命令，合并拖动产生的密集更新。外部变更通过同步好的模型快照更新页面，避免从游戏线程直接改 UI 数据。
- 验证边界值、配置重读和修改回写。长表单检查 150% 缩放下拖到底、松手和跨屏字体变化。

## Child · 原生嵌入

参考 [子窗口示例](../assets/sdk/example.cpp)。在 `HWND WINAPI createPage(HWND parent, void* context)` 内于当前 Hub UI 线程创建 parent 的直接 `WS_CHILD`。失败返回 `nullptr`。按客户区、`WM_SIZE` 和当前 DPI 排版。让 Hub 调整、显示和销毁根窗口，插件负责释放自有控件资源。

切页、返回目录、注销或用户选择不回到上次页面都可能销毁窗口。将配置、选择与待确认操作保存在插件模型中，每次创建重新绑定。处理销毁时断开订阅，避免异步回包访问旧 HWND。成功注销后再用 `UnregisterClassW` 释放自己的类。

## Window · 打开已有窗口

参考 [独立窗口适配示例](../assets/window.cpp)，在控制窗口处理项目未占用的 `WM_APP` 消息，显式执行显示、恢复及聚焦。没有 HWND 的覆盖层可用已有的渲染线程队列。保留原有窗口生命周期，重复点击已打开入口仍保持显示。

`BOOL WINAPI openWindow(HWND game, void* context)` 在 Hub UI 线程上接收请求。投递成功返回 `TRUE`，失败返回 `FALSE` 让 Hub 提供重试。不要把 game 当成插件的控制窗口。停止时让控制窗口拒绝新操作及清空遗留消息，保留回调引用的控制对象直到注销成功，再销毁该对象。

## 语言回调

用 `WphFindLanguageApiV1()` 查询可选接口。成功注册后填写 `WphLocalizationV1` 的 size、abi、name_zh、name_en、按需填写 description_zh、description_en 和 on_change，调用 `bind(handle, &labels)`。缺少翻译则回退注册文本。遇到 WPH_BUSY 保留句柄，稍后重试绑定。仅绑定成功才接管语言，get_language() 可从其他线程只读。

绑定返回前会在 Hub UI 线程通知一次，后续每次切换都会通知。回调使用注册上下文，page 仅在当前原生页挂载时有效，勿保留。保存语言供建页使用，对已有页原位改字并刷新布局，独立窗口投递到自己的 UI 队列。解绑用 bind(handle, nullptr)，成功注销会自动解绑。
