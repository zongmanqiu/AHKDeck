# agent/ — 脚本工具层与 MCP 端（m063／m064／m205／m258）

一句话：**工具定义的唯一真源**。谁驱动这 24 个公开工具都行，实现与清单只有 `Toolbox::Definitions()` 一份。

> **0.9.0 工作区与无头编辑口径**：`DeckWindow::RefreshMcpPolicy()` 把默认根目录放在 `roots`，把分组后的默认脚本和全部已接入且启用的外部工作区现有脚本放入精确 `files`，并用 `fileLabels`（取自统一的 `WorkspaceLabel()`，不显示绝对路径）提供「工作区 / 相对路径」显示名。
>
> `Toolbox::RefreshScripts()` 只对默认根做平铺枚举，不调用旧布局迁移，也不递归外部工作区；`RefreshScripts()` 带策略代际校验，枚举期间策略发生变化时丢弃旧表不提交。`SetPolicy` 在路径集合或显示标签变化时递增 `mPolicyGeneration`、清空 ID 表并作废旧编号（标签参与排序，别名改变可能重排）；脚本 ID 在进程内单调分配（`S1`…，计数器不回卷），刷新时按路径保留旧 ID——新增、删除、重排不会把已返回的 `Sx` 指向另一个脚本。
>
> 对已接入且启用的外部现有脚本，公开 MCP 只能按短期 ID 列出、读取和运行，不能按名称在外部目录创建、重命名或删除文件，也不能写回外部脚本。MCP 编辑改走 `Toolbox` 自己的后台 `WorkingCopy`，不再经过可见编辑区：`edit_editor(script=id)` 从受管磁盘基线重载并整文替换，`patch_editor/check_editor/validate_editor/run_editor` 操作同一缓冲，`save_script(script=id)` 是唯一公开写回口；外部工作区始终只读。`write_script` 仍只是内部测试分支，普通 MCP 会话返回未知工具，只有宿主以环境变量 `AHKDECK_ALLOW_INTERNAL_WRITE_SCRIPT=1` 启动时才开放。

```
Toolbox     24 个公开工具（Toolbox::Definitions() 唯一真源）+ 中性工具定义（ToolDef）；线程安全；只经 ../core/AiPolicy 写盘
McpServer   MCP stdio 端：从 Definitions() 渲染 tools/list；换行分隔 JSON-RPC，stdout 只放协议帧，日志走 stderr
```

## 为什么要有这一层

`ai/DeckAgent`（内建 OpenAI 兼容对话循环，m018）以前既是循环又是工具。m064 要加 MCP 端，
如果 MCP 那侧再写一份工具清单，就是"两处描述同一事实"——迟早互相指错。
所以工具先搬来这里（m063），**清单与实现只有一份**：`Toolbox::Definitions()` 定义，`Toolbox::Call()` 执行。

m065 把那个循环删了：模型、重试、上下文管理交给外部 MCP 客户端，它们比我们的 8 步循环
做得好（实测：`glm-4-flash` 会把 v1 语法写进工具参数，且两工具指令只走一步就停）。
现在这一层只有一个消费者（MCP 端）加一个不依赖模型的门禁，但**工具清单仍然只此一处**。

## 工具面

`list_scripts` / `read_script` / `edit_editor` / `check_editor` / `validate_editor`
/ `save_script` / `patch_editor` / `run_editor` / `run_script` / `get_session_output`
/ `stop_script` / `list_sessions` / `stop_all` / `inspect_ui` / `ui_pixel` / `capture_ui`
/ `send_input` / `ui_diff` / `assert_ui` / `wait_ui` / `lookup_help`
/ `check_input_target` / `list_runs` / `session_status`

- **m258 无头编辑链路**：`WorkingCopy` 保存脚本 ID、路径、磁盘基线、当前文本和策略代际，不再使用 `EditorSupplier/EditorSink/PendingEditor`。`edit_editor(script=id, content)` 是整文替换并重载磁盘基线；省略 `script` 则创建/复用未命名缓冲。其余编辑工具操作同一缓冲，均不直接落盘。
- `save_script` 是唯一公开写回口：`script` 必填且必须先由 `edit_editor`/`patch_editor(script=id, …)` 加载；只接受当前受管 roots 内的现有普通 `.ahk`，外部 `files` 只读。保存前重验策略代际、ID→路径和磁盘基线，冲突拒绝；先备份，按原编码/换行原子替换，未修改时幂等返回。
- `run_editor` 只运行后台缓冲：缓冲与磁盘一致时直接跑真实文件且不重写；脏缓冲只写 `temp\work\ai-editor-<pid>.ahk`，绝不修改脚本、外部目录或生成脚本目录兄弟预览。`A_ScriptDir`/相对 Include 的最终验证先 `save_script` 再 `run_script`。
- 只读情报（m243/obj16、m244 方向 A/B）：`check_input_target` 报前台窗口进程与「前台/自身两个进程的提权状态」，用来解释「热键/输入在管理员程序里没反应」——UIPI 会静默丢本进程发的输入，SendInput 返回值不可信，只能自查；`list_runs` 回查运行历史（每次 run 一条 JSONL、关窗不丢，每次一文件，Housekeeping 自动清理）；`session_status` 给长驻脚本的存活（WM_NULL 判活）与累计 CPU 秒/工作集内存/句柄数，独立无状态 Win32 采样、只读不发输入（m247/R3 起探针字段仅 `running` 会话携带——已结束会话的 pid 可能被无关进程复用，只报 state/rc/fatal）。三者都**不碰内核、不发送输入**，纯粹让 MCP/AI 能自查环境。
- 界面量测（m174／m187／m205）：`inspect_ui` 走 Win32 消息层，先看 HWND 树（全部控件），`items=true` 再补七类控件的条目与所有控件的当前值 `state`；`capture_ui` 用 `PrintWindow` 截脚本自己的窗口，`ui_pixel` 按屏幕坐标取单点色。目标是 `session`／`hwnd`／`pid` 三选一，所以也能看任意第三方程序。**不引入 UI Automation**：工具能看到的层级与 AHK 脚本用 `Control*`／`SendMessage` 能操作的层级对齐。字段口径见 `docs\MCP界面量测.md`。
- 模型只看脚本 **id**（`S1`…），看不到本机绝对路径（规则 9）。`list_scripts` 每次都重新枚举默认根目录，所以外部 agent 放进默认 `Scripts\` 的现有文件下一句就能看见；分组后的内置脚本与外部工作区脚本由窗口经 `RefreshMcpPolicy()` 放进策略的精确 `files`，随宿主扫描/工作区变化更新，不靠 `list_scripts` 递归外部目录。
- `write_script` **不在公开清单里**，普通 MCP 会话 `tools/call write_script` 返回未知工具；只有宿主以环境变量 `AHKDECK_ALLOW_INTERNAL_WRITE_SCRIPT=1` 启动时才开放该内部测试分支（`../../test/mcp_gate` 用它跑越界与写入回归，普通启动不暴露）。它不是后台工作缓冲的公开写回口；越界路径（`..`、盘符外、非 `.ahk`、设备名、备用数据流）一律拒绝；按名称新建只允许默认 `Scripts\`；`script=id` 与 `name` 两种写入都用当前策略重新校验解析后的目标：仅命中 `policy.files` 的路径必须当前存在且是普通文件——文件在磁盘上被删除或改名后，重新扫描前的旧路径与旧 id 都不能再被写成新文件。
- 常驻脚本：`run_editor`/`run_script` 超时后回 `state:"running"` + 会话号，由调用方 `stop_script`。「跑通」的结构化 verdict 归 m062。
- MCP 启动的会话与脚本行关联：`run_script` 在工具线程直接启动会话，不经过 `DeckWindow::StartPath()`；UI 的 `TrackSessions()` 首次在快照里发现该会话且它尚未结束时，会按路径 `FindScript(session.path)` 把 `session` 回填到对应脚本行，之后资源列、运行态与组头运行计数随该会话正常更新，不会出现「脚本在跑但行上没显示」。
- 写入回执（m101）：`edit_editor` / `patch_editor` / `save_script` / 内部 `write_script` 返回 `changed`、`lines_before`、`lines_after`、`first_changed_line`、`last_changed_line`（公共前缀/后缀逐行比较），调用方只重读改动的那几行即可。
- 有界输出（m101）：`get_session_output` 可选 `max_bytes`（默认 32768，范围 64–65536），并返回 `truncated` / `bytes`，调用方能分清"没有更多"与"上面还有被截掉的内容"。
- 静态检查（m102）：`check_editor` 只读后台工作缓冲做纯文本扫描（v1 专有命令、v1 命令式写法、`%var%` 引用、未闭合引号），`ok=false` 表示有 error 级问题；不执行、不修改缓冲、不落盘。
- 小补丁（m102）：`patch_editor` 支持 `replace` / `insert_after` / `delete`，`old_text` 必须唯一命中，否则整批拒绝、工作缓冲不变；`preview=true` 只回变更摘要、不修改工作缓冲。
- 脚本传参（m102）：`run_editor` / `run_script` 可选 `args`（最多 16 个），脚本里用 `A_Args` 读取。
- 语法预检（m103）：`validate_editor` 走内核自己的 `/validate` 模式——只解析、不执行、不落盘。验证入口只在命令行上有，且内核进程一旦加载过脚本就拒绝再验（`Line::sSourceFileCount` 保护），所以宿主把后台工作缓冲写成临时脚本、用 `--validate` 拉起一个短命进程；**m192 起该进程再启动一次官方内核子进程执行 `/validate`**，诊断由 `AHKDECK_ERROR_FILE` 写回 JSONL 报告。`rc=2` 表示有语法错，`findings` 带行号与内核原话；`ok=true` 即可运行。
- 协议级闭环（m159/m258）：`initialize` 回带服务端 `instructions`，固定顺序为 `list_scripts` → `edit_editor(script=id,content)` / `patch_editor` → `check_editor` → `validate_editor` → `run_editor`（脏缓冲只在 `temp\work` 试跑）→ `save_script(script=id)`（确需保留修改时显式写回受管原脚本）→ `run_script` 真实文件复验 `A_ScriptDir`/Include；失败时读 `errors[].source` 与 `stack`，用 `patch_editor` 改完再复验。`check_editor` 只是文本启发式、可能误报，语法以 `validate_editor` 为准；verdict 非 pass 时 `next` 指明下一步工具。

## 接入 MCP 客户端

**面向用户/AI 的接入说明就在发行包里**：`docs\MCP接入.md`（配置示例、24 个工具、典型提示词、边界、排错）；界面量测的字段语义与判读口径在 `docs\MCP界面量测.md`（m174／m205）。这些文档随 exe 分发；m258 后界面不再提供「帮助 > MCP 接入」菜单入口，按本文配置直接用 stdio 接入即可。
本节是开发者视角的同一份事实，不重复那份文档的内容。

产品本身不需要密钥、不联网；客户端把我们的 exe 当一个 stdio 服务进程拉起。
配置里的路径请换成你自己机器上的安装目录（文档不写任何人的绝对路径）。

WorkBuddy —— `~/.workbuddy/mcp.json` 或项目 `<dir>/.workbuddy/mcp.json`：

```json
{
  "mcpServers": {
    "ahkdeck": {
      "command": "<安装目录>\\AHKDeck.exe",
      "args": ["--mcp-stdio"]
    }
  }
}
```

Qoder —— MCP 服务（个人设置）或项目 `.qoder/config/mcp.json`，同样的两个字段。

两家的配置里都只有 `command`/`args`/`env`，没有 url ⇒ **只有 stdio 这一条路**。
`--mcp-stdio` 拉起的是 deck 窗口本身：工具层与 MCP 端点在该进程里，内置编辑/控制台 UI 不呈现（m258）；
**脚本各自跑在官方内核子进程里**（m192 起），宿主真退出时由 Job Object 一并回收。

### 行为边界

- `--mcp-stdio` 不走单实例唤醒：客户端需要**这个**进程活着当它的服务。
  因此如果你已经手开了一个 AHKDeck，再让客户端拉起，会同时存在两个 deck
  （各自读写同一个 `Scripts\` 与 `settings.json`）。已知边界，MCP 用哪个就只开哪个。
- 后台模式启动时，有托盘图标则 `StartMcpBackground()` 在启动端点后 `HideToTray()`；
  托盘不可用时窗口保持可见，避免隐藏后无法唤回。
- 客户端断开 stdin（EOF 或坏帧）⇒ 端点线程结束；后台模式用 `Fl::awake` 回到 UI 线程
  调 `RequestQuit()`，进程退出（`.main/src/ui/DeckUI.cpp:11744-11760`）。`StopMcp()` 采用
  协作取消并 `join`，不再 detach；读线程轮询 `mMcpRunning`，`Cancel()` 解阻塞中的工具调用。

## 门禁

```
../../test/mcp_gate/mcp_client.py            握手、清单等于工具真源、-32601/-32602、
                                        坏脚本→读到内核原话→改对→通过、越界拒绝、常驻判活
../../test/mcp_gate/fake_mcp_server.py       故意答错的假服务端（自证钉子）
../../test/mcp_gate/test_headless_edit.py    按 ID 载入、编辑不落盘、patch/check/validate、
                                        脏缓冲只在 temp\work 试跑、save_script 备份/幂等/
                                        冲突拒绝、run_script 真实目录复验
ctest: mcp_selftest（默认跑，无窗口） / mcp_headless（默认跑，无头编辑闭环）
       / mcp_stdio（LABEL=gui，AHKDECK_GATE_UI=1 才跑）
```

`mcp_selftest` 的判据是**必须翻红**：假服务端改协议版本、少报工具、把 `write_script`
放回清单、参数不用 JSON Schema、未知方法不给 -32601，客户端要逐条抓到才算量具是活的。
