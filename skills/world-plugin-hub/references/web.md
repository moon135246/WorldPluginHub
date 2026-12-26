# 托管网页与自动释放

## 注册与重建

1. 按 [Web 头](../assets/sdk/WorldPluginHubWeb.h) 和 [原生端示例](../assets/sdk/web.cpp) 用 `WphFindWebApiV1()` 查询 `WorldPluginHub_GetWebApi(1)`。填 `WphWebPageV1` 的 `size`、`abi = WPH_WEB_ABI_V1`、`id/name/version/root/context`。双向页用 `permissions = WPH_WEB_MESSAGES` 和 `on_message`，纯展示页用 0 和空回调。分别使用该表的 `register_page`、`unregister_plugin`。纯展示页无法发送自动释放许可。
2. Hub 按需创建 WebView2，同时只有一个活动网页。不要自己创建浏览器、引用 WebView2 SDK 或分发 Loader。用 `GetModuleFileNameW` 传自身模块句柄定位专属目录，例如 DLL 旁的 `MyPlugin/ui`。检查失败和截断，注册绝对路径，避免共享示例目录名 `web`。
3. 在本地外部脚本中先加载 [bridge.js](../assets/sdk/web/bridge.js)，调用 `wph.onMessage` 安装监听器再 `wph.send("ready")`。原生插件持有权威状态，每次 ready 都重发当前快照。重建时先恢复数据、路由、选择项及必要的草稿，再允许操作。组件解绑时调用监听器返回的函数。挂载会换 HTTPS 来源与 generation，避免依赖 localStorage、页面退出事件或隐藏后执行的定时器保全状态。

## 自动释放规则

| 发生的事情 | 0.3.1 的行为及插件责任 |
| --- | --- |
| 默认收起，保留上次页面 | Hub 降低内存目标，约 1.5 秒后尝试休眠。JS 可能暂停。持续任务在原生端执行。 |
| 收起满 10 秒 | 已显示过的页面声明可重建且待处理输入队列已空时，Hub 可关闭控制器并释放快照。注册仍有效。下次打开重新 ready，代次改变。 |
| 没有许可或处于编辑中 | 默认保留页面现场，休眠可能被 Runtime 拒绝。旧 Hub 可忽略新版许可。 |
| 玩家启用强制释放 | 满 10 秒会忽略保护。关闭“再次唤起时返回上次页面”会在收起时直接关闭页面。切页、重试或注销也能销毁页面。 |

自动释放由 Hub 计时和执行。不要另设销毁计时器、杀进程、收起时注销或改玩家设置。`wph.setCanUnload(false)` 只撤销本次挂载的自愿释放许可，不能阻止切页等强制关闭。需要跨关闭保留的草稿，在编辑过程中及时同步到插件的独立草稿模型，区分已应用值和草稿。跨游戏重启持久化沿用项目存储约定。未确认的数据可能丢失，应明确说明。

## 怎样决定整页可以释放

- 每次挂载从禁止开始。让一个页面级控制器统一决定，避免多个组件各自授权。在 `beforeinput`、`compositionstart`、开关、路由变化、异步操作等改变状态前立即 `wph.setCanUnload(false)`。框架中避免仅用延迟执行的 effect 撤销。
- 只有原生端已经确认当前版本可恢复、整页无未保存项、无进行中的操作，且焦点或输入法没有待提交内容时，才调用 `wph.setCanUnload(true)`。发送成功、排队成功和保存成功是三个不同阶段。请求失败、超时、离线或协议错误时保持禁止，给出可恢复的错误提示。撤销消息若发送失败，不能假定 Hub 已收到，尽快同步草稿并在桥恢复后再次撤销。
- [SDK 网页手记](../assets/sdk/web/app.js) 演示单字段保存期间禁用编辑，适合简单页面。正式接入还需补校验失败响应、超时与重试。支持连续编辑时用请求 ID 和本地编辑版本拦截迟到的确认，原生侧也要串行提交或校验版本，防止旧写覆盖新写。

### 可复用的单请求保护模块

[unload-guard.mjs](../assets/unload-guard.mjs) 是技能附带的可选模块。每次挂载创建一个实例，整个页面共用。适合串行读取快照和保存，忙时合并后续请求。若项目有并行协议，按相同原则汇总所有待处理请求。下例的 `ready` 和 `save` 都采用 JSON 并在原生端回传同一数字 ID，需要成对实现。SDK 原示例使用空 ready 和纯文本 save，不兼容下面的 JSON 示例。

```js
import { createUnloadGuard } from "./unload-guard.mjs";
const guard = createUnloadGuard(window.wph);
editor.addEventListener("beforeinput", guard.hold);
editor.addEventListener("compositionstart", guard.hold);
// 其他组件也在任何不可恢复的变化前调用 guard.hold()。
function request(name, data) {
  const id = guard.begin(); // 立即撤销许可
  if (id === null) return false; // 忙，调用方保留后续编辑并在前一次结束后再提交
  if (!wph.send(name, JSON.stringify({ id, data }))) {
    guard.finish(id, false);
    showSendError();
    return false;
  }
  return true;
}
const off = wph.onMessage((name, text) => {
  if (name !== "result") return;
  const result = parseAndValidateResult(text); // 项目实现，严格校验，非法则返回 null
  if (!result) return;
  const { id, ok, snapshot } = result;
  if (!guard.current(id)) {
    guard.finish(id, false); // 同一请求期间有新编辑则保留编辑，其他 ID 会被忽略
    return;
  }
  let safe = false;
  try {
    if (ok) {
      applyConfirmedSnapshot(snapshot); // 同步完成并校验，异步渲染时完成后再核对 ID
      safe = wholePageRestorable();
    } else showSaveError();
  } finally {
    guard.finish(id, safe);
  }
});
request("ready", null);
```

`guard.begin()` 分配本次挂载内的递增 ID。`finish` 只结束匹配请求，默认拒绝，只有显式传入 true 且期间无变化才尝试授权。超时结束用 `finish(id, false)`，在确定先前写入的结果前避免重复提交。应用框架异步更新时，全程保护，逐次检查是否仍是当前请求。不要在同一挂载内重建计数器。

## 通信与打包约束

- `on_message(handle, generation, event, text, context)` 的字符串只在回调期间有效。复制参数并保留原始句柄和代次。使用 `post(handle, generation, name, utf8)` 回复。`WPH_NOT_FOUND` 丢弃旧结果，绝不改投到新代次。`WPH_BUSY` 表示队列满，合并或有界重试。每方向最多 64 条。`WPH_OK` 仅表示排队。
- 事件名 `[a-zA-Z0-9_.-]{1,48}`，值为无 NUL 的 UTF-8 字符串，最多 16384 字节。两端校验事件白名单、长度、字段和范围。勿将文本直接当作文件路径、命令、脚本或 HTML。
- root 为本地固定盘绝对目录，最多 2048 个 UTF-16 码元，避开盘根、链接、联接和重解析点。非空 `index.html` 位于根层。相对路径大小写精确、最多 512 个字符，使用英文字母、数字及 `_-./@`。总计最多 512 个文件和目录，遍历深度上限 12，单文件 8 MiB，总计 32 MiB。只放允许公开的文件。
- 可用 html、css、js、mjs、json、png、webp、jpg、jpeg、gif、svg、ico、woff、woff2、ttf。仅同源静态 GET，使用本地外部脚本、本地或内联样式、本地字体、本地或 data 图片。去掉内联脚本、内联事件、eval、worker、iframe、外链、下载、CDN 和服务端依赖。表单阻止默认跳转。
- Vite 用 `base: "./"`，Vue 或 React 用哈希路由。发布 dist 的内容，检查相对路径、大小写、桥加载顺序及资源清单。可在最终解包目录运行 [网页预检](../scripts/check_web.py)，用 Python 3.10+ 传入网页根目录绝对路径。

```powershell
& $python "$skill/scripts/check_web.py" $packagedWebRoot
```

预检只核对静态资源树和入口 HTML 的常见直接引用。仍要在宿主里检查动态导入、CSS 依赖、实际消息和挂载流程。

## 宿主回归

1. 记录每次 ready 的句柄和代次。首次打开、短暂收起再唤起、切换到原生页再回来。检查已保存状态以及旧代次回包丢弃。
2. 开启返回上次页面、关闭强制释放。已确认状态收起约 15 秒，确认新代次 ready 和数据恢复。再用未提交的中文草稿、输入法组合或待确认写入重复测试，同代次应恢复现场。测试旧保存确认晚于下一次编辑、失败及重试。
3. 允许临时测试设置时，分别验证强制释放与返回目录后可重建，恢复原设置。检查缺 Runtime、加载失败、重试、缩放、键盘导航、快速切换、加载中注销和同 ID 重新注册。诊断可查游戏目录 `nativePC/plugins/WorldPluginHub/runtime.log`。
4. 可结合本次宿主的 WebView2 进程观察内存回落。按代次与状态变化判断是否释放，避免承诺固定内存或进程退出时间。

## 网页语言

为网页注册句柄绑定双语名称。双向网页用新版 bridge.js 的 `wph.onLanguageChange(lang => ...)` 获取初始及后续的 zh 或 en，组件卸载时调用返回的解绑函数。收到语言之前 `wph.language` 为 null。未获通知时保留独立入口。只更新文字和布局，保留用户输入和自动释放许可。重建后重新订阅。无消息权限的静态页无法接收语言通知。
