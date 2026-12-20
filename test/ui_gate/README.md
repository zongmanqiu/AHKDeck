# ui_gate — UI 冒烟（m014/m015）

这两个脚本会真的启动 `.build\AHKDeck.exe` 并操作窗口，**需要可交互桌面**（不是无头环境），
所以它们不在 ctest 默认门禁里；`5_test.bat` 跑的是几项文本静态检查与不带 `gui` 标签的 CTest（含 `session`/`journal`/`single_kernel` 等）。带 `gui` 标签的用例要 `AHKDECK_GATE_UI=1` 才跑，实际清单以 `CMakeLists.txt` 的 `add_test` 注册为准。

| 脚本 | 验证 |
|---|---|
| `smoke_ui.ps1 -Case run` | 选中探针→运行：心跳增长、宿主退出（`--quit`）后心跳停止、无 `#32770`；**m192 起脚本跑在内核子进程里，本用例尚未按进程外模型复验** |
| `smoke_ui.ps1 -Case boom` | 抛错脚本：控制台/JSONL 有 `severity=fail`、无弹窗、宿主正常退出 |
| `smoke_editor.ps1` | 选中即载入、追加注释、Ctrl+S 落盘（BOM/CRLF 不变）、保存并运行、无弹窗 |
| `smoke_editor_find.ps1` | 行号显示、查找选中、**全部替换落盘**、清单行仍在且 deck 不动用户脚本、无弹窗（m083：改成纯键盘驱动；session B 原来按 `y` 要求"移除清单行"，产品里既没有这个键也没有这个菜单项，已改成断言真实契约；m089 起查找栏是开关且默认折叠，Ctrl+H 因此按两次＝收起再展开，删除默认键 `Delete`） |
| `smoke_ui_detail.ps1` | 双击行运行、关宿主即停（走 `--quit`）、日志按钮回执、窗口几何重启恢复、无弹窗 |
| `smoke_workbench.ps1` | **m023 工作台四件事**：`Scripts\` 目录存在且 `--run` 能加载相对 `#Include`（`.inc` 由门禁写在探针旁）、全局快捷键启/停、双击=切换、Ctrl+Shift+M 走菜单桥（坐标原样到达）、重启换会话、快捷键条保存/清除、关闭=隐藏到托盘且脚本仍在跑、`--quit` 才真退出、无弹窗；**m024**：过滤框（过滤后点唯一可见行启动的是那个脚本而不是清单第 1 行）、清空后行号恢复；**m026**：右键一律 deck 菜单（在跑的行也一样，且此时不得出现 `#32768`）、每行「菜单」格弹脚本自己的托盘菜单（含从不定制菜单的脚本的默认菜单）、红绿灯是**像素**判据（在跑＝绿、没跑＝灰） |
| `show_hotkey.ps1` | **m108 显示/隐藏主窗口热键**：隔离的 `hotkeys.txt` 写入 `window.show=^!D` → 最小化的窗口按热键恢复；关闭按钮隐藏到托盘后按热键回到窗口并置前；快捷键对话框顶行是「窗口 > 显示/隐藏主窗口」并有截图。**注意**：隐藏后 `show()` 会重建 HWND（FLTK 把隐藏窗口移出窗口表），所以每次判据都按 pid 重新找窗口，不能拿旧句柄 |
| `tray_running_menu.ps1` | **m131/m132/m133 托盘「运行中」子菜单**：m132 起每个运行中脚本在「运行中」里是**真子菜单镜像**（悬停即向右展开脚本自己的菜单；宿主只读复制并重编号，选中按原始 id 回投 `WM_COMMAND`；读不到菜单的脚本退回 m131 两段弹出）。m133 起，无勾选/无位图的菜单不再预留左侧勾选列（`MNS_NOCHECK`，带勾或图标的层保持标准列），B 臂按顶层菜单截图的首个文字列断言（≤22 px）。三臂——A 空态菜单打开（「运行中」灰化由截图人工判定，m079 先例）；B 探针运行时托盘→运行中→脚本项 `RIGHT` 展开脚本**自己的**菜单且菜单项真实执行（marker 判据）；C 探针在菜单打开后被杀，选中残留行不得弹菜单、不得崩（"没在运行"守卫兜底）。探针用 `A_TrayMenu.Delete()`+单项 `TRAYMENU-PROBE`，启动判据是 `AutoHotkey` 类窗口（m192 起该窗口属于内核子进程，按 pid 定位；marker/hwnd 方案都不如它）。**自动化配方**（多次失败换来的）：先 `HideMain` 还原真实托盘形态；`FocusControl` 显示 16×16 控制窗口并用 `AttachThreadInput` 接管前台——**队列连接保持到整个菜单交互结束**；`keybd_event` 必带**扫描码**；菜单打开后**第一个键被吞**（先发牺牲 SHIFT 垫底）且约 400ms 内的键也在窗口内（静置 600ms）；借用焦点下子菜单**不会**靠 hover 定时器自展，须发 **RIGHT** 显式展开；选中判定用 `IsWindow(top)==false`（下一个菜单可能在两次轮询间出现，count==0 不可靠）；UIA 客户端一加载菜单就会秒死，禁止引入 |
| `check_choice_labels.ps1` | 文本门禁：`Fl_Choice::add()` 的分隔符必须是 `\|`（用 `\n` 只会得到一个项）。带 `-SelfTest`；扫不到 `add()` 调用即判失败 |
| `check_empty_state.ps1` | **m125/m254 空列表提示**：文本门禁——`ScriptBrowser::draw` 必须在 `size() == 0` 时调 `DrawEmptyHint(mOwner->ShowNoScriptsHint())`（判据是活动工作区脚本数＋筛选状态，不是全局总数或 `size()`）、两句文案（`还没有脚本` / `没有匹配的脚本`）都在、`ScanScripts` 扫描前建 `Scripts\`。带 `-SelfTest`（好样本干净、三个坏样本各被规则抓住）；扫不到 `DrawEmptyHint` 即判失败 |
| `check_plain_function_keys.ps1` | **m254/m254-后续 裸功能键修饰键门禁**：文本门禁，限定只扫 `DeckWindow::handle` 函数体到 `DeckWindow::resize` 之前；必须从 `Fl::event_state()` 计算含 ALT/META 的修饰键并派生 `plain = mods == 0`，期望键集合 `{2,5,6,7,8,9,11}` 的裸键兜底必须全部存在、不重复，且每个条件同时带 `plain` 与 `explicitBinding`（显式全局绑定优先，内置兜底不抢键）。防的是 `Alt+F6` 仍报告 `FL_F+6` 而被当成裸 F6 重启选中脚本。`-SelfTest` 覆盖好样本干净，以及未加守卫的 F6、缺失 F11、重复 F2、缺 `explicitBinding` 四个坏样本都被抓住 |

`smoke_workbench.ps1` 还会用产品自己的「复制」按钮把控制台读回来（`Get-DeckConsole`），
这样判断依据是 deck 说了什么，而不是我猜它做了什么；剪贴板属于用户，读之前先存、读完还原。

`Stop-Deck.ps1` 是共用的收尾通道：m023 之后关闭按钮＝隐藏到托盘，所以门禁要真退出必须调
`AHKDeck.exe --quit`，不再拿 WM_CLOSE 当"关宿主"。

用法（项目根执行）：

```powershell
powershell -STA -NoProfile -ExecutionPolicy Bypass -File .main\test\ui_gate\smoke_editor.ps1
powershell -STA -NoProfile -ExecutionPolicy Bypass -File .main\test\ui_gate\smoke_editor_find.ps1
powershell -STA -NoProfile -ExecutionPolicy Bypass -File .main\test\ui_gate\smoke_ui_detail.ps1
powershell -STA -NoProfile -ExecutionPolicy Bypass -File .main\test\ui_gate\smoke_ui.ps1 -Case run
powershell -STA -NoProfile -ExecutionPolicy Bypass -File .main\test\ui_gate\smoke_workbench.ps1
powershell -STA -NoProfile -ExecutionPolicy Bypass -File .main\test\ui_gate\show_hotkey.ps1
powershell -STA -NoProfile -ExecutionPolicy Bypass -File .main\test\ui_gate\tray_running_menu.ps1
```

要点（踩过的坑，见 m015 §5）：输入一律用 `PostMessage`（`WM_CHAR`/鼠标消息）＋ `keybd_event`，
不依赖前台焦点；**注入的 `Ctrl` 要留 250 ms 让 app 泵到消息**
（`GetKeyState(VK_CONTROL)` 读不到就是没按住，`Ctrl+F` 会变成打一个字母 "f"）。
截图默认**不做**（`-Capture` 才做）：`PrintWindow` 在忙的桌面上会一直等一个不绘图的窗口，
把门禁挂在图片上没有意义；`CopyFromScreen` 可行但要先把窗口拉到前台。
截图落点在 `.temp\ui_gate_shots`，**不写项目根**。
探针脚本临时复制到 `.build\Scripts`，结束时连同产物一起删除。
隔离靠 `AHKDECK_SETTINGS` / `AHKDECK_HOTKEYS` 指向 `.temp`，不碰真实用户目录；
需要单行清单时，先把 `.build\Scripts\*.ahk` 临时挪到 `.temp\m016\scripts-stash`，结束后再移回。
**点击坐标会随布局变**：m037 之后列表占了 `x=0..575`、编辑区从 `x≈578` 才开始；
旧的 `(520,200)` 那一击现在打在列表栏上（会抢走焦点）。
能用键盘就别用坐标（m083 的 `smoke_editor_find.ps1` 已全部改成键盘）。
