# AHKDeck

**[⬇️ 下载 0.9.2 (Gitee)](https://gitee.com/qiuzongman/AHKDeck/releases/download/0.9.2/AHKDeck_0.9.2.zip)**
｜ **[⬇️ 下载 0.9.2 (GitHub)](https://github.com/zongmanqiu/AHKDeck/releases/download/0.9.2/AHKDeck_0.9.2.zip)**

> AHKDeck: [Gitee](https://gitee.com/qiuzongman/AHKDeck) ｜ [GitHub](https://github.com/zongmanqiu/AHKDeck)
> 脚本仓库: [Gitee](https://gitee.com/qiuzongman/ahk-v2-scripts) ｜ [GitHub](https://github.com/zongmanqiu/ahk-v2-scripts)

## 定位

**纯粹、精简的 AutoHotkey 脚本管理器，同时为 AI 提供完整的 MCP 脚本开发能力。** AHKDeck 不内置编辑器、控制台或文件管理器；脚本与附件由你喜欢的编辑器和资源管理器维护，宿主专注运行、热键、状态与托盘。

## 特点

- **轻量列表**：名字即状态。运行中的脚本名保持深色并在末尾显示绿色小圆点；未运行脚本用灰色名字；最后运行失败保留红色标记。CPU / GPU / 内存只对运行中脚本显示。
- **可靠会话**：每个脚本运行在独立子进程，批量启动/停止/重启、常驻输出与退出回执由宿主管理；真正退出时由 Job Object 回收子进程。
- **真实文件夹组织**：一级子文件夹自动成为可折叠分组；可接入多个已有文件夹作为工作区。脚本增删改与附件整理交给资源管理器，分组目录仍可从空列表右键新建；宿主只读扫描并反映磁盘变化。
- **快捷键与托盘**：脚本快捷键按工作区/分组隔离，可在右侧快捷键格录制；标题栏关闭默认隐藏到托盘，退出只放托盘菜单，「设置 > 快捷键…」管理窗口与命令快捷键。程序没有隐藏的 F2/F5/F6/F7/F8/F9/F11 裸键或 `Ctrl+Shift+M/C` 兜底。
- **空载低耗**：静态列表不逐拍重建，资源采样无脚本时 10 秒、运行中 2 秒；列表高速拖动采用 16 ms 合并刷新，停止后回落空闲占用。
- **外部工具链**：脚本右键可用记事本打开、编译为独立 EXE、查看信息、打开所在文件夹；「脚本」菜单提供记事本打开、编译为 EXE 等入口，「脚本 > 获取脚本…」管理官方脚本。
- **MCP 辅助开发**：外部 AI 客户端通过 stdio 接入，保留读取、后台编辑、文本检查、内核校验、试运行、显式保存、运行真实脚本与界面量测；不依赖任何可见编辑器或控制台。外部工作区只读，写入仅限受管脚本并先备份。
- **更新说明**：直接渲染 `docs/maintainer/HISTORY.md` 当前版本小节的 Markdown 基础排版，不维护第二份摘要。

## 窗口

菜单只保留四组：

- **视图**：显示工作区栏、窗口圆角、窗口阴影。
- **脚本**：运行、停止、重启、用记事本打开、编译为 EXE；所有工作区运行/停止；添加工作区、打开工作区文件夹、切换下一个工作区、刷新所有工作区、获取脚本。
- **设置**：仅「选项…」「快捷键…」，两项紧邻、无分隔线；界面不提供打开临时文件夹或配置文件的入口。
- **帮助**：使用说明、关于、检查更新。

脚本右键只保留运行/停止、重启、用记事本打开、编译为 EXE、信息、打开所在文件夹、查看运行日志；上次运行失败的行首红色标记处悬停，会提示右键「查看运行日志」看原因。分组右键只保留整组运行/停止、展开/收起、打开工作区文件夹。没有「文件」「编辑」菜单，没有内置编辑器/控制台/查找替换/自动保存，也没有右键移动、重命名、删除或重复的快捷键菜单项。

## MCP 工作流程

1. `list_scripts` 取得受管脚本 ID，`read_script` 读取磁盘原文。
2. `edit_editor(script=id, content=…)` 从磁盘基线载入后台工作缓冲并整文替换；`patch_editor(script=id, edits=[…])` 做小补丁。两者都不落盘；省略 `script` 使用未命名缓冲。外部工作区脚本只读。
3. `check_editor` / `validate_editor` 检查缓冲，`run_editor` 试运行。未保存的脏缓冲只在 `temp\work` 生成预览副本，不修改脚本，也不在脚本目录留下预览文件；`A_ScriptDir` 相关验证先保存再用 `run_script`。
4. `save_script(script=id)` 显式写回受管原脚本：保留原编码/行尾，保存前核对基线，磁盘已被外部修改则拒绝覆盖；先备份再原子替换。未修改时幂等返回。
5. `inspect_ui / ui_pixel / capture_ui / send_input / assert_ui` 等继续用于运行脚本后的界面量测。

工具协议与客户端配置见 [MCP 接入](docs/MCP接入.md)，开发闭环见 [MCP界面量测](docs/MCP界面量测.md) 与 [脚本开发流程](docs/脚本开发流程.md)。

## 构建

需要 Windows x64、MSVC C++ 工具链与 Windows SDK、CMake（至少 3.16）、NMake、MSBuild，以及下载工具 curl/tar。
MCP 门禁另外需要 Python；未找到 Python 时 CMake 不注册这些测试。

当前构建脚本要求源码位于工作区的 `.main/` 子目录；`.3rd/`、`.temp/`、`.build/` 与其同级，分别存放依赖、构建中间物和成品。它们是相对目录约定，不绑定本机位置。

从该工作区执行：

```bat
.main\tools\build\full.bat
```

流程：工具链检查 → 下载依赖 → 应用补丁 → 构建 → 测试，失败即停。
日常增量构建用 `.main\tools\build\4_build.bat`，验证用 `.main\tools\build\5_test.bat`。
产品包含 `AHKDeck.exe` 与唯一内核 `AutoHotkey64.exe`（官方 AutoHotkey v2.0.31 ＋ m192 补丁），
不是单文件分发；这一个 EXE 既被宿主按会话启动，也是「脚本/编译为 EXE」复制的底座（m192 P4 起
不再有 `AutoHotkey64.dll` 或 `tools\`）。脚本同步到 `.build/Scripts/`。
发行包由 [tools/build/6_package.ps1](tools/build/6_package.ps1) 用 7z 生成，白名单见 [tools/build/打包清单.md](tools/build/打包清单.md)。
依赖版本以 [tools/build/deps.txt](tools/build/deps.txt) 为准，详细步骤见 [tools/build/build_readme.md](tools/build/build_readme.md)。

## 文档导航

| 文档 | 职责 |
|---|---|
| [目录结构说明](docs/maintainer/目录结构说明.md) | 文件放哪里、模块职责与依赖 |
| [宿主开发指南](docs/maintainer/宿主开发指南.md) | 修改流程、线程边界与验证 |
| [文档清单](docs/maintainer/DOCS_MANIFEST.md) | 改动后应同步哪些文档 |
| [更新历史](docs/maintainer/HISTORY.md) | 各版本的新增、修复与门禁记录 |
| [UI 说明](src/ui/README.md) | 当前交互与共享控件职责 |
| [引擎说明](src/engine/README.md) | 会话、错误记录与生命周期 |

许可见 [LICENSE](LICENSE)；第三方组件与分发说明见 [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md)。
