# AHKDeck 构建说明（build/）

[full.bat](full.bat) 依次执行 1 体检 → 2 下载 → 3 补丁 → 4 构建 → 5 测试，任一步返回失败即停。
各步可单独重跑；`4_build.bat` 包含 FLTK、官方内核 EXE 和 AHKDeck 主程序构建。m192 P4 起内核只有一个产物（`AutoHotkey64.exe`），AHK_H 的 DLL 与 `tools\` 编译底座已退场。
路径变量集中在 [_common.bat](_common.bat)，依赖来源与版本固定在 [deps.txt](deps.txt)。
下文 `.main/`、`.3rd/`、`.temp/`、`.build/` 均为工作区相对路径，不是本机固定位置。

## 快速上手

```bat
cd .main\build
full.bat                 :: 一键全链路
1_check_env.bat          :: 只读体检（新机器先跑这个，看缺什么）
4_build.bat              :: 只重编译（不重下载）
5_test.bat               :: 只跑测试
```

有用的开关（环境变量）：

| 开关 | 作用 |
|---|---|
| `AHKDECK_FORCE_DOWNLOAD=1` | 无视缓存与在位检查，全部重下重解压 |
| `AHKDECK_FORCE_FLTK=1` | 清掉 `.temp\fltk-build` 重编 FLTK |
| `AHKDECK_FORCE_KERNEL=1` | 强制重建官方内核 EXE |
| `AHKDECK_SKIP_PATCH=1` | 4_build 里跳过补丁重放；full.bat 本身不自动设置此变量 |
| `AHKDECK_GATE_UI=1` | 5_test 额外运行 GUI 标签测试；默认只跑非 GUI CTest 及静态检查 |
| `AHKDECK_CHAINED=1` | 抑制脚本结尾的 pause（full.bat 自动设置） |
| `AHKDECK_MSVC_ROOT` / `AHKDECK_SDK_ROOT` | 显式指定工具链路径（msvc_env.bat 三级探测的第一级） |

## 目录契约

| 东西 | 去处 |
|---|---|
| 第三方源码 | `.3rd\<库名>\`（永不放编译产物） |
| 下载缓存 | `.temp\download_cache\` |
| FLTK 构建树 | `.temp\fltk-build\` |
| 内核构建树与产物暂存 | `.temp\kernel_build\`（MSBuild 中间物）、`.temp\kernel_official\AutoHotkey64.exe` |
| CMake 构建树 | `.temp\cmake_build\` |
| 测试 exe | `.temp\bin\` |
| 成品（恰好两个 PE） | `.build\AHKDeck.exe`、`.build\AutoHotkey64.exe` |
| 编译底座 | **不单独存在**：`core\ExeCompiler` 直接复制 `.build\AutoHotkey64.exe` 并写入脚本/图标/版本资源。`4_build.bat` 会清掉旧布局残留的 `.build\AutoHotkey64.dll` 与 `.build\tools\`；缺内核即判构建失败 |
| 脚本目录 | `.build\Scripts\`（CMake `deck_scripts ALL` 目标只负责创建该目录；脚本由用户自行放入） |

## 构建约束

1. **脚本编码**：`.bat` 使用 ASCII＋CRLF，`deps.txt` 使用 ASCII，避免 cmd 的 OEM 代码页解析问题。
   修改批处理后使用 [tools/lint_bats.ps1](tools/lint_bats.ps1) 检查编码、行尾、括号和重定向等问题。
2. **下载与解包**：GitHub 源码归档使用 `codeload.github.com` 直链，具体 URL 以
   [deps.txt](deps.txt) 为准；tar 使用 `_common.bat` 从 `%SystemRoot%\System32` 解析的版本。
3. **单向补丁同步**：[3_patch.bat](3_patch.bat) 以 `fc /b` 比较后按需复制，避免无条件刷新时间戳。
   内核文件先过 [guard_patch.ps1](guard_patch.ps1) 基线校验；补丁归档是权威来源。
4. **FLTK 钩子核验**：[check_fltk_patch.ps1](check_fltk_patch.ps1) 从补丁归档提取实际 `deck*`
   外部钩子名，在 `fltk.lib` 中检查；缺失强制重编，编完仍缺失则失败。
   这不是完整行为测试，也不应将这些实际符号盲改为其他前缀。
5. **NMake 构建树**：[4_build.bat](4_build.bat) 检查缓存生成器，避免混用生成器。
   复用缓存前仍应确认生成规则完整；当前脚本没有检查 `build.make` 完整性的门禁。
6. **宿主编译选项**：[CMakeLists.txt](../../CMakeLists.txt) 使用 C++17、静态 CRT，并对 MSVC 开启
   `/utf-8`；`/W4 /WX` 按自有目标设置，不全局施加给第三方目标。FLTK 配置同时传入
   `CMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded` 和 `FLTK_MSVC_RUNTIME_DLL=OFF`。
7. **官方内核 EXE**：[build_kernel.bat](build_kernel.bat) 只构建 `.3rd\AutoHotkey-v2.0.31-src\AutoHotkeyx.sln`
   的 `Release / x64`，产物复制到 `.temp\kernel_official\AutoHotkey64.exe`；`OutDir`、`IntDir` 指向
   `.temp\kernel_build\official_bin\`、`.temp\kernel_build\official_obj\`。补丁目录里的任一文件比产物新
   （或 `AHKDECK_FORCE_KERNEL=1`）就重编。成功后递归清理第三方树中的 `temp` 暂存目录，保持 `.3rd` 只有源码。
   详见 [官方内核补丁说明](../patches/AutoHotkey-v2.0.31/README.md)；AHK_H 的两条旧配置不再构建。
8. **自动化调用**：从 PowerShell 用 `cmd /c 'full.bat'`；单步调用先设置
   `$env:AHKDECK_CHAINED='1'` 避免 pause。`full.bat` 自行设置链式标志，子调用应保存并恢复它。
9. **批处理重定向**：echo 文本中的未转义 `<`、`>` 会被 cmd 当成重定向，展示路径使用 `:` 分隔，
   不使用裸 `->`；必须输出尖括号时正确引用或转义，避免覆盖产物。

## 测试范围

[5_test.bat](5_test.bat) 先检查 AHK_H 专有名称（历史静态名单：官方内核没有这些内置名，防止脚本再用到）、行右键「查看运行日志」可见入口与失败行 gutter 提示（m260/m261）、下拉项分隔、窗口装饰约束、空列表提示，以及 `DeckWindow::handle` 不含裸功能键兜底（m258）；
再运行 `ctest -V --output-on-failure -LE gui`，输出落到 `.temp/cmake_build/gate_ctest_verbose.log`。
**m195 的跳过审计**：`shipping_gate/gate_no_skip.ps1` 先跑 `-SelfTest`（坏样本必须判红、好样本必须判绿、空日志必须判红），
再扫描真实日志里的 `AHKDECK_SKIP:` 标记——条件分支被跳过即判失败，绿色 ctest 摘要不再等于通过；
日志里没有 ctest 摘要行也判失败，防止重定向坏掉后假绿。设置 `AHKDECK_GATE_UI=1` 后追加 GUI 标签测试。
**m202 的版本一致性**：`kernel_version` 断言 `core/Version.h::kKernelVersion` 与 `ahkversion.h` 的
`RAW_AHK_VERSION`／`AHK_VERSION_N`、`deps.txt` 的 tag、出货 `AutoHotkey64.exe` 的 ProductVersion 四处一致；
`kernel_version_selftest` 用两份污染样本反证该门禁会变红。升级官方内核时，改完参数必须同步改这三处，
门禁会拦住漏改。默认非 GUI 项数按 `ctest -N -LE gui` 现算，不写固定数；当前含 `workspaces` 以及默认（非 gui）的 `mcp_selftest`、`mcp_headless`。`mcp_stdio` 与 `housekeeping_gate` 标了 `gui`，只在 AHKDECK_GATE_UI=1 时跑，不计入默认。Python 不可用时不注册真实 MCP 测试，改注册 `mcp_python_missing` 哨兵：它打印 `AHKDECK_SKIP:` 让 `gate_no_skip` 判红，但整链失败，不会假绿。
测试注册以 [CMakeLists.txt](../../CMakeLists.txt) 为准。`build/gen_update_json.py --check` 是发版前人工校验，不在 `5_test.bat` 或 CTest 默认门禁内；`build/7_release.ps1` 只在发版预检中核对 `update.json.notes` 与 `HISTORY.md` 当前版本小节一致。
默认流水线不含 `gui` 标签用例，也不运行所有 `test/` 脚本；手动 UI 冒烟和成品对拍需单独调用并满足各自前置条件。

## 打包

发行包由助手用 **7z** 打包，规则与文件清单见 [打包清单](打包清单.md)。
[6_package.ps1](6_package.ps1) 按白名单从 `.build` 取件，暂存到 `.temp\package-<版本>\`，
产出 `.build\AHKDeck_<版本>.zip`；`settings.json`、`hotkeys.txt`、`Logs\`、`Backups\`、
`update.cache.json` 等运行期文件一律不入包。zip 里的版本号取自 `CMakeLists.txt` 的
`project(AHKDeck VERSION ...)`。
