# ui/ — 工作台界面层

负责 FLTK 工作台、脚本列表、主题、对话框、托盘、快捷键、会话轮询与 MCP 工具任务队列；下层不反向包含 UI。编辑器、控制台、查找条对象仅作为未挂载的遗留后端缓冲存在，不是可见界面。

> **0.9.0 现行口径**：m258 已移除可见编辑器/控制台、文件/编辑菜单、窗口级裸功能键兜底与应用内文件整理入口。m257 及更早关于编辑器、旧列序、应用内移动/重命名/删除的描述只作历史，不再作为现行界面口径。

## 文件职责

| 文件 | 职责 |
|---|---|
| `DeckUI.{h,cpp}` | UI 入口、脚本列表、菜单、配置接线、会话轮询与 MCP 工具任务队列；编辑器/查找替换/控制台仅为未挂载遗留缓冲 |
| `Theme.{h,cpp}` | 色板、主题初始化、`Style*` 与滚动条等绘制函数；定义 FLTK 补丁的颜色钩子 |
| `ThemeWidgets.h` | `HoverButton`、`DeckCheckButton`、`SettingsChoice`、`FitButtonRow`、`DeckScroll` 共享控件与按钮布局，使用 Theme 的颜色和绘制函数 |
| `DeckDialog.{h,cpp}` | 对话框公共骨架、内容起点、居中显示与显示后的窗框安装；可缩放对话框同时切换窗口样式与标题栏按钮，不进任务栏 |
| `AboutDialog.{h,cpp}` | 「关于」对话框：两行可点仓库与内嵌二维码；行号与面板绘制共用同一常量 |
| `UpdateDialog.{h,cpp}` | 「帮助 > 检查更新」：状态行、版本、说明滚动区、下载进度；说明由 `MarkdownView` 渲染 `update.json.notes` |
| `ScriptDownloadDialog.{h,cpp}` | 「脚本 > 获取脚本…」：搜索、三态脚本行、详情与下载进度；多源清单合并显示「来源」，订阅交给 `SubscribeDialog` |
| `SubscribeDialog.{h,cpp}` | 获取脚本的订阅入口；先取清单再入列，地址写入 `scripts.custom` |
| `SourceChoice.{h,cpp}` | 来源下拉的唯一工厂 `MakeSourceChoice()`，当前仅由 `OptionsDialog` 调用 |
| `ScriptInfoDialog.{h,cpp}` | 行右键「信息」的只读窗：自述头字段与磁盘事实，长中文值自行折行 |
| `OptionsDialog.{h,cpp}` | 「设置 > 选项…」：官方下载源与临时文件保留时长；不写说明文字 |
| `DeckTitleBar.{h,cpp}` / `DeckFrame.{h,cpp}` | 自绘标题栏、窗口按钮及工作台窗框接线、缩放与最大化 |
| `WindowFrame.{h,cpp}` / `WindowShadow.{h,cpp}` | 原生窗框、圆角与分层阴影 |
| `NativeHooks.{h,cpp}` | 托盘、全局热键、隐藏控制窗口与退出通知；托盘「运行中」镜像脚本自己的菜单，退出只从托盘或 `--quit` 触发 |
| `HoverMenuBar.h` | 菜单栏悬停交互 |
| `BlinkInput.h` / `CaretBlink.h` / `ImeInPlace.{h,cpp}` | 输入控件、光标闪烁与 IME 就地组合；主要用于快捷键录制 |
| `FltkErrorChannel.{h,cpp}` | 接管 FLTK 的 `Fl::error` / `Fl::warning`：写 stderr 并带重入保护；旧版本曾写可见控制台，m258 后无该显示面 |
| `HotkeyCapture.h` | 快捷键录制与显示；显示层把单个字母统一转大写，存储仍是 AHK 语法 |
| `NativeSubclass.h` / `BandColourSource.h` | 原生子类化与条带颜色接口 |
| `DeckIcon.h` | exe 资源标识；资源源文件在 `../../assets/image/` |

## 当前工作台

- 可见菜单只有「视图 / 脚本 / 设置 / 帮助」。帮助菜单只有使用说明、关于、检查更新，**没有「MCP 接入」项**；接入文档仍是 `docs\MCP接入.md`，随包 `docs\` 由 CMake 常驻目标 `AHKDeckStage` 从 `.main\docs\` 复制到 `.build\docs\`，不再走 `POST_BUILD`。窗口关闭通常隐藏到托盘，退出只从托盘或 `--quit` 触发。
- 剩余菜单命令默认均无快捷键；绑定入口只有「设置 > 快捷键…」。窗口内菜单快捷键与系统级脚本热键仍分层保存、冲突去重；m258 删除了全部窗口级裸功能键兜底（F2/F5/F6/F7/F8/F9/F11）与 Ctrl+Shift+M/C 兜底，不再偷占键位。
- 脚本列表支持过滤、排序、分组折叠与工作区切换。行右键仅运行/停止、重启、用记事本打开、编译为 EXE、信息、打开所在文件夹、查看运行日志（接 `OpenSessionLog()`，用记事本打开该会话 JSONL；无日志时弹信息框，不写进已失效的 `Append()`）；上次运行失败的行首 2px 红条所在 gutter 悬停显示 `Fl_Tooltip` 提示，指向「查看运行日志」（m261，非模态）；分组右键仅整组运行/停止、展开/收起、打开工作区文件夹。应用内新建/重命名/移动/删除脚本、分组整理与旧文件菜单入口已删除，磁盘整理交给资源管理器。
- 「脚本 > 获取脚本…」「编译为 EXE」「帮助 > 关于/检查更新/使用说明」保持不变；自动更新说明来自 `update.json.notes`，由 `../../tools/build/gen_update_json.py` 从 `HISTORY.md` 生成。随包脚本清单与离线帮助索引仍由构建期放入 `docs\`。
- 配置仍在程序旁 `settings.json` / `hotkeys.txt`，支持 `AHKDECK_CONFIG` / `AHKDECK_SETTINGS` / `AHKDECK_HOTKEYS`；日志由 engine 写到 `temp/logs/`。旧 `ui.editor/list_pct/console_pct` 不读不写。

- **m258 极简管理器界面**：可见菜单只保留视图（工作区栏/圆角/阴影）、脚本（运行/停止/重启、记事本、编译、工作区/刷新/获取脚本）、设置（仅选项/快捷键，紧邻无分隔线；不提供打开临时文件夹或配置文件入口）、帮助；文件、编辑、退出菜单及所有窗口级裸功能键兜底删除，退出仅托盘。`mShowEditor` 固定 false，旧 `ui.editor/list_pct/console_pct` 不读不写；原编辑器/控制台对象仅保留为未挂载的后台遗留缓冲，MCP 新路径不再依赖。脚本右键只保留运行/停止、重启、记事本、编译、信息、打开文件夹；分组右键只保留整组运行/停止、展开/收起、打开文件夹。`kColRun` 宽度固定0且标题隐藏，名字单元自绘：运行=text1+名字后7px RunningGreen圆点，未运行=text2灰字，焦点仍用 highlight1；双击启停、齿轮、快捷键、失败红条保留。
- 列表滚动合并、资源节拍、主题与更新窗 Markdown 渲染的现行实现见 `m256`/`m257` 段对应的 `ScriptBrowser`、`ResourceSampler`、`MarkdownView`；这些只改显示与热路径，不恢复 m258 已删除的入口。

## 线程与复用边界

`OnTick` 消费 engine 记录、原生 Intent 和 `ToolJob`。MCP 使用 `agent/Toolbox` 自有后台 `WorkingCopy`：`edit_editor` / `patch_editor` 只改缓冲，`check_editor` / `validate_editor` / `run_editor` 读同一缓冲，脏缓冲只在 `temp\work` 临时副本试跑；公开 `save_script` 核对基线、备份后写回受管 `Scripts\` 现有脚本，外部工作区仍只读。隐藏的 `write_script` 仅供内部测试门控，不在公开 `tools/list`。没有另一套 AI 事件队列。

新增对话框复用 `DeckDialog`，内容放在 `ContentTop()` 以下，经 `ShowCentered()` 显示；按钮和滚动容器复用 `ThemeWidgets.h`，不要复制控件实现。`Theme.h` 不承担控件类定义。

FLTK 的 `FL_MOVE` 派发给**最后创建**且包含指针的子控件：覆盖整面板的 `BorderOnlyBox` 必须建在需要悬停的子控件**之前**，否则 `Fl::belowmouse()` 会吞掉 `FL_ENTER`。旧查找栏按钮曾按此修好悬停，m258 后查找栏不再可见。

MCP 行为见 [工具说明](../agent/README.md)。验证范围见 [宿主开发指南](../../docs/maintainer/宿主开发指南.md) 与 [UI 门禁说明](../../test/ui_gate/README.md)。
