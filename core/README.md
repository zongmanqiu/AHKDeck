# core/ — 纯逻辑层

**规则：禁止 include 任何 `ui/`、`engine/`、FLTK 头；不用 Windows GUI API。** 这是可测试性的根基，
本模块的单元测试不依赖 GUI；项目另有真实会话、协议与 UI 门禁。

| 文件 | 职责 |
|---|---|
| `Version.{h,cpp}` | **两个**版本常量，各自唯一源：`kVersionMajor/Minor/Patch` ＋ `VersionString()` 来自 CMakeLists 的 `project(... VERSION)`（产品版本）；`kKernelVersion` ＋ `KernelVersionString()` 是官方内核版本（m202，状态栏／关于界面／MCP 文案共用）。两者升级节奏不同，不要合并。`test_version` 钉住形状，`ctest kernel_version` 断言内核参数与 `ahkversion.h`／`deps.txt`／出货 PE 的 ProductVersion 一致 |
| `TextFile.{h,cpp}` | 文本编码、换行与文件读写 |
| `Settings.{h,cpp}` | 窗口几何与旧 INI 读写；JSON 配置接线在 ui/DeckUI.cpp |
| `Hotkeys.{h,cpp}` | 快捷键语法解析与绑定存储。**两个作用域**：`ParseAhkHotkey()` 是系统全局热键（RegisterHotKey，必须至少一个修饰键，**或裸功能键 F1–F24**，m117）；`ParseMenuShortcut()` 是菜单/命令快捷键（窗口内，允许裸命名键 F1–F24/Del/Enter，裸字母数字仍拒绝） |
| `Json.{h,cpp}` | JSON 数据结构、解析与输出 |
| `ScriptCatalog.{h,cpp}` | m146 官方脚本清单与安全安装：`scripts.json` 解析（耐受 BOM、坏项跳过并计数、`name` 路径白名单、只收 https）、本地 `@version` 解析与三态判定、清单缓存读写（**m179**：`ManifestSource` 取代旧的 Gitee/GitHub 枚举；官方两个镜像共用 `docs\scripts.json` 一份缓存，自定义源按 URL 的 FNV-1a 各存一份到 `temp\work\catalogs\`；`CustomSourceLabel()` 从地址取域名当来源名；`DownloadUrlFor()` 官方按用户选的镜像取字段，自定义源 gitee 优先 github 兜底；**m180**：清单顶层允许是对象 `{name, scripts}`，`CatalogResult.name` 带出清单自报的名字，数组形状照旧无名字），以及 `.part → 校验 → .old → 原子替换 → 失败还原`。校验（m160）按用户口径只看头部 `@name` + `@version` 与清单严格相等（复用 `ScriptHeader` 解析器，与信息窗同一口径；官方脚本不加哈希、不比大小，旧的 `size_kb` 容差段已删除，`size_kb` 仅留在清单里供信息窗显示）。**m227/0.5.0**：包安装入口落 `Scripts\<名>.ahk`、其余文件落 `Scripts\<名>\`；`MigrateLegacyScriptFolders()` 把 0.4.x 的 `<名>\<名>.ahk` 搬平（幂等；目录空了才删，有附件保留为数据目录）。不依赖 FLTK 与线程 |
| `Workspaces.{h,cpp}` | m253/0.8.0 工作区：本地目录引用、稳定来源 ID、别名/启用/重定位、已登记分组（含内置 `builtinGroups`）与 `settings.json.workspaces` 容错读写。`ValidateGroupName` 提供分组目录名的公共校验（分组登记、重命名与旧虚拟分组迁移共用，非法名称不触碰磁盘）。`ScanDirectory` 只用 Win32 枚举：根直属 `.ahk` 归未分组；一级普通子目录直属至少一个 `.ahk` 自动成组，或者虽为空但名称已登记时保留成组；无脚本且未登记的日志/缓存/空目录、隐藏/系统/链接目录、根脚本同名附件目录都忽略；组只读直属 `.ahk`，更深层和 preview 文件不读；目录无权限或枚举不完整的分组不输出半套脚本（已登记的空组头仍可保留）。扫描不写盘；拒绝非目录、UNC/设备、reparse 根及与受管 `Scripts`/`temp` 重叠的引用。`Load` 对重复工作区 id 大小写不敏感（重复项跳过），`RenameRegisteredGroup` 匹配旧名大小写不敏感。分组折叠状态按工作区＋分组（含未分组）记在 `workspaces.foldStates`，由窗口（DeckUI）读写，`Workspaces::Save` 原样保留该成员。不依赖 FLTK |
| `ScriptGroups.{h,cpp}` | m227 列表分组：**纯视图**，不碰磁盘。0.8.0 起界面分组真源是真实一级文件夹（`Workspaces` 扫描派生）；`settings.json` 顶层 `scripts` 节点里的 `ungrouped_collapsed` 与 `groups[{name, collapsed, members[]}]` 只作为旧虚拟分组的一次性迁移输入，`MigrateLegacyGroups()` 迁完即清空并保存，旧成员表不再参与运行时保存；`mDisplayGroups` 仍用本模块装配行计划。旧格式 `Load/Save` 只读写 `scripts` 节点自己的键（`scripts.custom` 原样保留）；成员键是相对 `Scripts\` 的路径，`\`/`/` 归一、ASCII 忽略大小写。`BuildRows()` 每组先出组头（空组也出）、折叠即跳过成员、搜索时扁平化；折叠状态本身由窗口记在 `workspaces.foldStates`。`PruneMissing()` 清掉已不存在的成员。不依赖 FLTK |
| `ScriptHeader.{h,cpp}` | m151 脚本自述：`==UserScript==` 块解析（`; @键 值`，值到行尾全部保留）、文件字节/修改时间/行数，以及 `42.8 KB（43,788 字节）` 口径。`ReadScriptVersion` 是清单与信息窗共用的唯一入口 |
| `AiPolicy.{h,cpp}` | 工具文件操作路径校验与备份，不是脚本执行沙箱。m160 起拒 UNC/`\\?\` 设备路径，并逐级检查 reparse point（junction/符号链接混入白名单目录也出不去）。`ResolveAiScriptPath(..., aForWrite=true)` 对仅命中 `policy.files` 的外部路径还要求文件当前存在且是普通文件：磁盘上已删除或改名的旧白名单路径不能再被写成新文件 |
| `ResourceStats.{h,cpp}` | **m196/m197**：本体 ＋ 各运行中脚本的资源占用（CPU% / 内存＝专用工作集（任务管理器口径）/ 线程 / 句柄 / GPU）。`SampleWithChildren()` 一次 PDH 采集按 pid 分组、一次 Toolhelp 快照数线程、per-pid CPU 历史带创建时间防复用；返回 host / children / total 三段，状态栏画 total，`ResourceCellText()` 读 children 供列表三列（右对齐、s9 字号自绘），口径同源。`Sample()` 是 `--stats` 用的本体读数。只做测量（psapi、Toolhelp、PDH），不碰窗口、不依赖 UI/engine/FLTK。**指标定案只有 CPU/GPU/内存三项**，显存与磁盘/网络/提交量均不纳入（理由见 HISTORY m197） |
| `AppPaths.{h,cpp}` | m177 运行期产物的唯一路径真源：`temp\` 及其 `logs\` / `backups\` / `work\` / `deleted\` 四个子目录（`TempDirUnder()` 逐级建目录，展示用 `AppTempRelative()` 给正斜杠相对路径）。**新增临时产物只能走这里**，别再往 exe 旁边另起一级目录 |
| `Housekeeping.{h,cpp}` | 启动清理（m109/m177）：`settings.json` 的 `housekeeping.max_age_days`（默认 30，`0`＝关闭，界面档位 7/30/180）驱动**整个 `temp\` 根**的按时间清理；递归删文件后删空目录，不跟目录联接，占用中的文件只记数。删空子目录由调用方 `EnsureAppTempLayout()` 补回 |
| `ExeCompiler.{h,cpp}` | m172 脚本编译为 EXE。**m188 起不调用 Ahk2Exe**：复制唯一内核 `AutoHotkey64.exe`（m192 P4 起不再有 `tools\` 底座，运行与编译共用同一个 PE），在同一个 `BeginUpdateResource` 句柄里依次写脚本（`RT_RCDATA` 序数 1）、图标（复用底座图组 id，只换帧）、版本（自拼 `VS_VERSIONINFO`）；编译期校验 spawn `AHKDeck.exe --validate`，失败时把内核诊断原文回传。覆盖契约＝先 `AHKDeck.exe --validate` 通过再把旧目标改名 `.old`（同下载器），`backedUp` 只报本轮事实；底座缺失 fail-closed 报「请用完整安装包」。无 FLTK、无窗口 API，阻塞式——由调用方放 worker 线程 |
| `ValidatePreflight.{h,cpp}` | m243/A1：`--validate` 加载期副作用预检。出货 2.0.31 的 `#DllLoad` 在加载时真调 `LoadLibrary`+PIN（早于 validate 提前退出），故 validate_editor 写临时脚本前先扫描：拦非空 `#DllLoad`、越界 `#Include`（经 `AiPolicy::ResolveIncludeTarget` 判白名单）、求不出的 `%变量%`。纯字符串逻辑，可单测 |
| `HelpIndex.{h,cpp}` | m243/F1：从随包 `docs/help-index.json` 建 `name→syntax` 索引（精确、大小写不敏感、`StrPut` 指针稳定供 FLTK tooltip）。编辑器签名浮窗与 MCP lookup_help 共用这一份单一真源 |
| `LaunchPolicy.{h,cpp}` | m243/F3：`BuildRunCommandLine` 把 `/force` 作为内核开关放在脚本 filespec 之前（AHK 硬约束），脚本参数留在其后（进 A_Args）；`HasForceSwitchBeforeScript` 供门禁判定开关落点。防 AI 副本顶掉用户同名脚本 |
| `RunHistory.{h,cpp}` | m244/B：运行历史。`AppendRun` 每次 run 写一条 `run-<ts>-<session>.jsonl` 到 `temp\logs`（每运行一文件，复用 Housekeeping 按 mtime 清理——单一追加文件 mtime 永远「现在」会无限增长）；`ListRuns` 倒序读回、坏文件跳过。字段 ts/trigger/script/verdict/session/durationMs/rc/finished/fatal/logPath |
| `ProcProbe.{h,cpp}` | m244/A：`session_status` 的无状态进程采样。`ProbeProcess` 只读 Win32（GetProcessTimes 累计 CPU 秒 / GetProcessMemoryInfo 工作集 / GetProcessHandleCount），刻意不碰有状态的 `ResourceSampler`（避免 MCP 线程竞态）、无 sleep；`FormatProcProbe`/`ProbeFormatBytes` 纯格式可单测 |

依赖方向见 [.main/目录结构说明.md](../目录结构说明.md)：`core ← engine ← ui`，反向 include 一律不许。
