# ui_gate — UI 冒烟（m014/m015）

这两个脚本会真的启动 `.build\AHKDeck.exe` 并操作窗口，**需要可交互桌面**（不是无头环境），
所以它们不在 ctest 默认门禁里；`tools/build/5_test.bat` 跑的是几项文本静态检查与不带 `gui` 标签的 CTest（含 `session`/`journal`/`single_kernel` 等）。带 `gui` 标签的用例要 `AHKDECK_GATE_UI=1` 才跑，实际清单以 `../../CMakeLists.txt` 的 `add_test` 注册为准。

| 脚本 | 验证 |
|---|---|
| `smoke_ui.ps1 -Case run` | 选中探针→运行：心跳增长、宿主退出（`--quit`）后心跳停止、无 `#32770`；**m192 起脚本跑在内核子进程里，本用例尚未按进程外模型复验** |
| `smoke_ui.ps1 -Case boom` | 抛错脚本：控制台/JSONL 有 `severity=fail`、无弹窗、宿主正常退出 |
| `smoke_editor.ps1` | **历史脚本（m258 后失效）**：依赖 F2 打开可见编辑器并用 Ctrl+S 落盘；当前无编辑器路径，仅留档，不作为现行冒烟 |
| `smoke_editor_find.ps1` | **历史脚本（m258 后失效）**：依赖可见编辑器查找栏（Ctrl+F/H）与全部替换落盘；当前入口与默认键均已删除，仅留档 |
| `smoke_ui_detail.ps1` | 双击行运行、关宿主即停（走 `--quit`）、窗口几何重启恢复、无弹窗；**历史用例**：其中日志回执靠裸 F11，m258 后不再成立 |
| `smoke_workbench.ps1` | 全局脚本热键启/停、双击切换、右键 deck 菜单与行内菜单格、过滤、重启、隐藏托盘后 `--quit` 真退出；**历史用例**：Ctrl+Shift+M 菜单桥与旧列坐标断言在 m258 后失效，不能整段作为现行验收 |
| `show_hotkey.ps1` | **m108 显示/隐藏主窗口热键**：隔离的 `hotkeys.txt` 写入 `window.show=^!D` → 最小化的窗口按热键恢复；关闭按钮隐藏到托盘后按热键回到窗口并置前；快捷键对话框顶行是「窗口 > 显示/隐藏主窗口」并有截图。**注意**：隐藏后 `show()` 会重建 HWND（FLTK 把隐藏窗口移出窗口表），所以每次判据都按 pid 重新找窗口，不能拿旧句柄 |
| `tray_running_menu.ps1` | **m131/m132/m133 托盘「运行中」子菜单**：每个运行中脚本是真子菜单镜像，悬停向右展开脚本自己的菜单；无勾选/无位图的菜单不再预留左侧勾选列。三臂覆盖空态、运行中展开真实执行、以及脚本被杀后的残留行守卫。自动化用 `AttachThreadInput` 接管前台、带扫描码的 `keybd_event`、RIGHT 显式展开；UIA 客户端一加载菜单就会秒死，禁止引入 |
| `check_choice_labels.ps1` | 文本门禁：`Fl_Choice::add()` 的分隔符必须是 `\|`（用 `\n` 只会得到一个项）。带 `-SelfTest`；扫不到 `add()` 调用即判失败 |
| `check_empty_state.ps1` | **m125/m254 空列表提示**：文本门禁——`ScriptBrowser::draw` 必须在 `size() == 0` 时调 `DrawEmptyHint(mOwner->ShowNoScriptsHint())`（判据是活动工作区脚本数＋筛选状态，不是全局总数或 `size()`）、两句文案（`还没有脚本` / `没有匹配的脚本`）都在、`ScanScripts` 扫描前建 `Scripts\`。带 `-SelfTest` |
| `check_plain_function_keys.ps1` | **m258 无裸键兜底门禁**：文本门禁，限定扫 `DeckWindow::handle` 到 `DeckWindow::resize` 之前，断言其中没有任何 `FL_F+n` 裸功能键兜底；`-SelfTest` 用无兜底好样本与含裸 F2/F6 的坏样本反证门禁会变红 |
| `check_session_log_entry.ps1` | **m260/m261 会话日志入口门禁**：文本门禁——行右键必须含 id 10 与 `OpenSessionLog(aIndex)`，`OpenSessionLog()` 里不得写进已失效的 `Append()`、无日志提示必须走 `ShowInfoDialog()`；`ScriptBrowser::handle` 必须在 `LastRunFailed()` + `GutterCellRect()` 命中的 gutter 上给出 `Fl_Tooltip` 提示并 `exit` 清除；`-SelfTest` 反证缺入口、死路提示与缺 tooltip 都会变红。取代 m258 后失效的 `check_console_owner.ps1`（仅留档） |

`smoke_workbench.ps1` 还会用产品自己的「复制」按钮把控制台读回来（`Get-DeckConsole`），
这样判断依据是 deck 说了什么，而不是我猜它做了什么；剪贴板属于用户，读之前先存、读完还原。

`Stop-Deck.ps1` 是共用的收尾通道：关闭按钮＝隐藏到托盘，所以门禁要真退出必须调
`AHKDeck.exe --quit`，不再拿 WM_CLOSE 当"关宿主"。

用法（项目根执行）：

```powershell
powershell -STA -NoProfile -ExecutionPolicy Bypass -File .main\test\ui_gate\smoke_ui.ps1 -Case run
powershell -STA -NoProfile -ExecutionPolicy Bypass -File .main\test\ui_gate\smoke_workbench.ps1
powershell -STA -NoProfile -ExecutionPolicy Bypass -File .main\test\ui_gate\show_hotkey.ps1
powershell -STA -NoProfile -ExecutionPolicy Bypass -File .main\test\ui_gate\tray_running_menu.ps1

# 历史脚本（m258 后失效，仅留档，不要作为现行冒烟入口）：
# powershell -STA -NoProfile -ExecutionPolicy Bypass -File .main\test\ui_gate\smoke_editor.ps1
# powershell -STA -NoProfile -ExecutionPolicy Bypass -File .main\test\ui_gate\smoke_editor_find.ps1
# powershell -STA -NoProfile -ExecutionPolicy Bypass -File .main\test\ui_gate\smoke_ui_detail.ps1  # 内含裸 F11 日志回执
# smoke_workbench.ps1 中的 Ctrl+Shift+M 菜单桥断言同样属于历史用例。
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
能用键盘就别用坐标；历史脚本 `smoke_editor_find.ps1` 曾全部改成键盘，但 m258 后编辑器路径已删除。
