# AHKDeck 的 MCP 接入

AHKDeck 自带一个 **MCP stdio 端点**，实现的是标准 MCP 协议，**不绑定任何 AI 客户端或 Agent**。
只要对方支持 MCP stdio，就能按本文的通用配置接入；文中列出的客户端只是配置示例，不是支持范围。

挂到支持 MCP 的 AI 客户端（Trae、Qoder、WorkBuddy、Claude Desktop、Cursor…）之后，AI 可以：

- 列出脚本库、按 ID 读取脚本；
> **m258：界面不再有编辑器。MCP 使用后台工作缓冲**：`edit_editor(script=id, content=…)` 从受管脚本的磁盘基线载入并整文替换（不落盘）；省略 `script` 时使用/创建未命名缓冲。`patch_editor(script=id?, edits=[…])` 小改同一缓冲；`check_editor / validate_editor / run_editor` 检查或试跑该缓冲。确需修改磁盘时调用 `save_script(script=id)`：仅限受管 `Scripts` 内现有脚本，保存前核对基线并先备份；外部工作区只读。下文旧“编辑区/用户手动保存/同目录预览”表述由本节取代。

- 往后台工作缓冲写脚本（不落盘，用 `save_script` 显式保存）；
- 运行后台工作缓冲 / 运行已有脚本，**拿到内核原话的报错：行号 + 那一行原文 + 调用链**；
- 读会话输出、停止常驻脚本；
- **量出脚本窗口的控件树与像素色**，核对布局到底落在哪。

于是「AI 写 → 跑 → 读错 → 改 → 再跑」这条闭环不需要人复制粘贴。

## 通用接入：两个字段就够了

AHKDeck 是一个**标准 MCP stdio 服务**。任何支持 MCP stdio 的客户端，只要能配置
`command` 和 `args` 两个字段就能接入，不需要装插件，也不绑定某个特定 AI。最小配置见
下方「一、两个字段」：`command` 指向 `AHKDeck.exe`，`args` 为 `["--mcp-stdio"]`。
配好后重启客户端即可；若客户端要求，在它的连接器管理页对该服务点 **Trust**。

## 便捷命令（可选，不是接入前提）

不想手写 JSON 时，程序提供两条便捷命令帮你把上面两个字段写进本机配置：

```bat
AHKDeck.exe --mcp-init                  :: 打印 WorkBuddy / Claude Code / Cursor 三份配置块（同一 mcpServers 结构，可改用于其他客户端）
AHKDeck.exe --mcp-install workbuddy     :: 可选：写入 WorkBuddy 配置
AHKDeck.exe --mcp-install claude        :: 可选：Claude Code（~/.claude.json）
AHKDeck.exe --mcp-install cursor        :: 可选：Cursor（~/.cursor/mcp.json）
```

`--mcp-install <客户端>` 只是**便捷示例**，不在列表里的客户端用 `--mcp-init` 拿到配置块
照样能接。写入前显示目标与当前条目并请求确认；已有配置会保留其它 MCP 项和未知字段，
并留一份 `.bak` 备份。非交互脚本里加 `--yes` 可跳过确认。命令只写**本机用户目录**，
不碰仓库、不写任何密钥。手动配置始终有效，且与便捷命令等价。

## 一、两个字段

```json
{
  "mcpServers": {
    "ahkdeck": {
      "command": "<AHKDeck 安装目录>\\AHKDeck.exe",
      "args": ["--mcp-stdio"]
    }
  }
}
```

只把 `<AHKDeck 安装目录>` 换成解压出来的那个文件夹，其余原样。JSON 里路径用 `\\`（或 `/`）。

放置位置因客户端而异，下表是几个常见示例，**不是支持范围限制**——其它客户端按它自己的
MCP 配置规则放置即可，内容都是上面那段 `mcpServers`：

| 客户端 | 位置 |
|---|---|
| Trae | 设置里的 MCP 服务，或项目的 MCP 配置 |
| Qoder | 个人设置 → MCP 服务，或项目 `.qoder/config/mcp.json` |
| WorkBuddy | `~/.workbuddy/mcp.json` 或项目 `.workbuddy/mcp.json` |
| Claude Desktop | `claude_desktop_config.json` 的 `mcpServers` |

如果客户端读的是单独的 json 文件，上面整段就是文件内容，一个字都不用改。
配好后重启客户端，工具列表里应出现 24 个，按用途分八组：

| 用途 | 工具 |
|---|---|
| 看与改源码 | `list_scripts`、`read_script`、`edit_editor`、`patch_editor`、`save_script` |
| 检查与运行 | `check_editor`、`validate_editor`、`run_editor`、`run_script` |
| 会话与输出 | `get_session_output`、`list_sessions`、`stop_script`、`stop_all` |
| 界面量测 | `inspect_ui`、`capture_ui`、`ui_pixel`、`ui_diff` —— 字段语义与判读口径见 [MCP界面量测](MCP界面量测.md) |
| 交互验证 | `send_input` —— 把鼠标/滚轮/键盘消息注入会话窗口，验证回调用错（K32）、右键菜单挂错（K45/K46）、滚轮焦点（K29）这类「截图全是常态」的交互 bug |
| 判定与等待 | `assert_ui`、`wait_ui` —— 让工具直接给出 `verdict=pass/fail`，不必自己读界面树判断；等窗口/列表异步就绪用 `wait_ui`。参数与判读口径见 [MCP界面量测](MCP界面量测.md) |
| 语法查询 | `lookup_help` —— 离线查 AHK 函数签名与参数，见下文第五节 |
| 环境情报（只读） | `check_input_target` —— 前台窗口进程与提权状态，解释「热键/输入在管理员程序里没反应」（UIPI 静默丢弃，SendInput 返回值不可信）；`list_runs` —— 回查运行历史，每次运行一条、关窗不丢，用 `ts`/`session` 定位某次 run，`logPath` 是那次的输出日志；`session_status` —— 长驻脚本的存活与资源占用（累计 CPU 秒、工作集内存、句柄、WM_NULL 判活；探针字段仅 `running` 会话携带，已结束会话仍报 session/name/state/pid/rc/fatal/probe_valid=false，但不带资源探针——pid 可能已被复用，不再挂别人的读数）。三者只读、不发送输入、不改内核，纯供 AI 自查环境 |

`list_scripts` 同时列出内置「默认」工作区与已接入且启用的用户工作区中扫描到的外部脚本，外部条目的显示名带「工作区名 / 工作区内相对路径」（工作区名经统一消歧，不显示绝对路径），同名脚本仍各有独立的短期 ID。对已经存在的外部脚本，公开 MCP 可以按短期 ID 列出、读取（`read_script`）和运行（`run_script`）；读取与运行在使用 ID 对应路径前会按当前策略重新校验，已停用或移除的工作区、变成重解析点的路径、已消失的文件都会被拒绝。它不能按名称在外部目录新建、重命名或删除文件，也没有按 ID 写外部脚本的公开工具——`write_script` 不在公开 `tools/list` 里，普通 MCP 会话调用它会返回未知工具。公开 MCP 对外部脚本保持只读；需要修改时由用户用外部编辑器自行处理。公开的 `edit_editor` / `patch_editor` 只能操作受管 Scripts 的后台工作缓冲，不直接改外部文件。内部测试用的 `write_script` 只有宿主以环境变量 `AHKDECK_ALLOW_INTERNAL_WRITE_SCRIPT=1` 启动时才开放，不属于公开接入能力；它对只命中 `policy.files` 的外部路径同样要求文件当前存在且是普通文件，文件在磁盘上被删除或改名后，重新扫描前的旧路径也不能被写成新文件。工作区停用或移除后，下一次调用会按新的范围重建清单与 ID；同一次运行内新增、删除或重排脚本不会让已有编号改指另一个脚本。

这份文档只讲「怎么接、怎么跑、怎么排错」。界面量测是另一份，需要核对布局时再读，
免得每次把用不上的口径一起带进上下文。

## 二、怎么跟 AI 说

```
用 ahkdeck 的 MCP 工具帮我写一个 AHK v2 脚本：每 5 秒在 A_ScriptDir 下追加一行时间戳。
先写入后台工作缓冲，经 check_editor / validate_editor 检查后运行，看到报错就改，必要时用 save_script 保存，直到 rc=0。
```

AI 的典型动作是 `list_scripts` → `edit_editor` / `patch_editor` → `check_editor` → `validate_editor` → `run_editor` → 读 `errors[]` → 修改并复验；确需落盘时 `save_script` 后用 `run_script` 验证真实路径。

`edit_editor` 还会回 `changed` 与 `lines_before` / `lines_after` / `first_changed_line` /
`last_changed_line`，改完只重读变动的那几行；`get_session_output` 可用 `max_bytes`（默认 32768）
限制读取长度；省略 `after_offset` 时，`truncated:true` 表示更前面的尾部输出被截掉，带 `after_offset` 时表示当前游标后还有未读内容。要连续跟读同一个会话时，
把上次返回的 `next_offset` 作为 `after_offset` 再读，只拿新增部分；返回 `rewound:true`
表示日志被轮转或截断过（游标已从 0 重来），`log_rotated:true` 表示旧文件已存为 `.1`。

会话不是只能靠记住编号：`list_sessions` 列出本次宿主里所有会话（编号、脚本名、状态、rc），
`stop_all` 一次停掉所有还在跑的会话并回报 1 秒后仍在的数量。

## 三、出错之后：定位到具体哪一行

`errors[]` / `warnings[]` 里的每一条都是内核在**出错那一刻**抓到的事实，不是事后猜的：

| 字段 | 内容 | 用来回答 |
|---|---|---|
| `line` | 出错行号 | 是哪一行 |
| `source` | **那一行的原文** | 那行到底写了什么，不用去数行 |
| `message` | 内核原话 | 为什么错 |
| `extra` | 内核的 `Specifically:` 片段 | 错在表达式的哪一截 |
| `file` | 文件名（叶子，不是全路径） | 哪个文件 |
| `func` | 出错时正在执行的函数 | 在谁的函数体里 |
| `stack` | 调用链，顶层在前，每帧 `文件 (行) : [函数] 该帧原文` | 怎么走到这儿的 |

```json
{
  "kind": "error", "phase": "runtime", "severity": "fail_or_ok",
  "file": "ai-editor.ahk", "line": 11,
  "source": "    x := n / 0",
  "func": "Inner",
  "message": "Divide by zero.",
  "stack": "ai-editor.ahk (11) : [Inner] x := n / 0\nai-editor.ahk (7) : [Outer] Inner(3)\n> timer"
}
```

`warnings[]`（最多 5 条）是 `#Warn` 那一类，形状相同。它常常比错误更有用：`#Warn` 报的
「这个变量可能从未赋值」通常就是拼错的变量名，而它不会让脚本失败。

判读时的三条口径：

1. **`file` 是叶子名**，因为工具输出不许带盘符路径。同一次运行里出现两个同名文件才是问题
   （`#Include` 了别处的同名文件），否则按名字对得上就行。
2. **`line` 数的是它自己那个文件**，不是后台工作缓冲的行。`script_dir=temp` 时运行的是临时副本，
   内容和后台工作缓冲一致、行号也一致；一旦脚本 `#Include` 了别的文件，就得看 `file` 是谁。
3. **`stack` 是「怎么到这儿」的唯一线索**。同样是第 11 行，从热键里进来和从定时器里进来
   是两种完全不同的修法。`> timer`、`> OnMessage`、`> Gui` 这类行是线程入口。

`validate_editor` 的 `findings[]` 同样带 `line` / `source` / `message` / `extra`，所以
「语法错在哪一行」在没跑起来之前就能看清。

## 四、检查与运行

运行前可以先让 AI 调 `check_editor`：它做纯文本静态检查，能提前发现 v1 残留写法
（如 `MsgBox, 123`、`%var%`）和未闭合引号，省掉一次必然失败的运行。
想确认「语法到底能不能过」时调 `validate_editor`：它用内核自己的解析器校验后台工作缓冲，
**只解析、不执行**；有语法错时 `rc=2`，`findings` 带行号与内核原话，`ok=true` 就说明可以运行。
两者都可传可选 `script`：指定时先把受管脚本载入工作缓冲；检查/校验本身不改文本、不落盘。
只改一两行时用 `patch_editor`：按 `replace` / `insert_after` / `delete` 顺序应用 1-20 项，
`replace` / `delete` 的 `old_text` 必须唯一命中，否则整批拒绝、工作缓冲不变；
`preview:true` 只回变更摘要，不改工作缓冲也不落盘。

服务端在 `initialize` 里回带 `instructions`：上面这条「写 → 静态排查 → 内核验证 →
运行 → 读错 → 修」的闭环由客户端直接注入模型上下文，不必写进提示词。
`check_editor` 的 `error` 只是文本启发式、可能误报，**语法能否通过一律以
`validate_editor` 为准**；`run_editor` / `run_script` 在 `verdict` 非 `pass` 时还会回带
`next`，直接说明下一步该调哪个工具（`get_session_output`、`patch_editor`、`stop_script`）。

**运行期产物只有一个根**：exe 旁的 `temp/`（m177）。`temp/logs/` 是会话 JSONL，
`temp/work/` 是校验与 `script_dir=temp` 的试跑副本，`temp/backups/` 是公开 `save_script`
与内部测试分支 `write_script`（仅宿主以环境变量显式开启时可用）的写前备份，`temp/deleted/`
是列表中删除的脚本回收目录。工具结果里的路径都写相对形式（`temp/logs/...`），要给人看就把绝对路径
拼上 exe 目录。这四类文件共用同一个保留策略：「设置 > 选项…」选永不 / 7 / 30 / 180 天，
每次启动清一次。

## 五、语法查询：不确定就查

`lookup_help` 查的是随包的离线索引（`docs\help-index.json`，356 页，由官方
`AutoHotkey-v2.0.31-help/AutoHotkey.chm` 生成）。索引与本机内核 `AutoHotkey64.exe`（2.0.31）
同版本；查不到就说明不是这一版的内建 API，以官方文档为准，拿不准先 `run_editor` 试一次。
网上那份 Markdown 镜像只到 2.0.18，比它旧。

**为什么要有它**：写错的 API 大多不是语法错。参数顺序颠倒、选项名拼错、把格式串当初始值，
这些代码能解析、能运行，只是做得不对。`validate_editor` 和 `run_editor` 都拦不住，
因为它们只看「能不能跑」。唯一的解法是写之前查一下。

```
lookup_help(query="StrSplit")
→ {"ok":true,"query":"StrSplit","exact":true,"total":1,
   "hits":[{"name":"StrSplit",
            "syntax":"Array := StrSplit(String , Delimiters, OmitChars, MaxParts)",
            "summary":"Separates a string into an array of substrings using the specified delimiters.",
            "params":[{"name":"String","type":"String","desc":"A string to split."},
                      {"name":"Delimiters","type":"String or Array","desc":"If blank or omitted, ..."}]}]}
```

判读三条：

1. **`exact` 分真假**。`true` 表示按名字或别名精确命中，可以照抄签名。`false` 只是模糊命中，
   先看 `name` 是不是你要的那个再决定——查 `Str` 会给你 `StrSplit`、`StrLen`、`StrReplace` 一串。
2. **`name` 可能是合页名**。AHK 的帮助会把同族函数写在一页，所以会看到
   `Send / SendText / SendEvent / SendInput / SendPlay`、`Run / RunWait`、`Gui Object`。
   这时看 `aliases`：你用哪个名字，看哪个参数表。
3. **`hits` 为空不是出错**。它会给 `hint`。换成英文名再查——中文描述匹配不到任何东西，
   因为索引里的正文是英文。

`full=true` 才回示例代码。示例平均 360 字节，是单条回答里最大的一块，默认不给。

索引缺了或坏了会直接报 `读不到 docs\help-index.json`。它随程序分发：装完整就有，
不需要联网，也不需要再装一份 AutoHotkey。索引本身由 `tools/make_help_index.py`
从 chm 生成，换内核版本时重跑一次即可。

## 六、边界

- **不泄露本机路径**：脚本相关输出只给脚本 `id`（`S1`…）和文件名，不给盘符全路径；
  环境诊断工具 `check_input_target` 例外，会返回前台进程路径用于解释 UIPI；越界路径
  （`..`、非 `.ahk`、设备名等）直接拒绝。
- **外部工作区脚本只能列出、读取和运行**：公开 MCP 对已接入且启用的外部现有脚本可按短期 ID
  列出、读取、运行，不能按名称在外部目录创建、重命名或删除文件，也没有按 ID 写外部脚本的公开工具。
  外部脚本内容由用户用外部编辑器自行处理；公开 MCP 不修改外部文件。
  内部测试分支 `write_script` 不在公开清单里，普通会话调用返回未知工具；仅宿主以
  `AHKDECK_ALLOW_INTERNAL_WRITE_SCRIPT=1` 启动时开放，供越界/写入回归使用，详见第一节。
- **`--mcp-stdio` 拉起的是 deck 窗口本身**：脚本由宿主启动的独立 AutoHotkey64.exe 子进程运行，关掉宿主时一并结束。
  它**不走单实例唤醒**——所以别在已经手开一个 AHKDeck 的情况下再让客户端拉一个，
  两个窗口会各自读写同一份 `Scripts\` 与 `settings.json`。
- **客户端断开**（stdin 关闭）只结束端点线程，窗口照常可用；窗口关闭 = 服务结束，
  客户端下次调用会失败重连。
- 协议是换行分隔的 JSON-RPC 2.0；端点日志走 **stderr**，不污染协议帧。

## 七、排错

| 现象 | 处理 |
|---|---|
| 客户端里看不到 ahkdeck | `command` 是否指向 `AHKDeck.exe`、`args` 是否为 `["--mcp-stdio"]` |
| 启动报「找不到内核」或 `--run` 不工作 | `AutoHotkey64.exe`（官方 2.0.31 ＋ m192 补丁）必须与本 exe 同目录，且是发行包里的那份；包内不应再有 `AutoHotkey64.dll` 或 `tools\` |
| 工具调用超时 | 常驻脚本会返回 `state:"running"`，先 `get_session_output`，再 `stop_script` |
| 想手工验证 | `AHKDeck.exe --version` 正常即说明 exe 可用；MCP 只多了一条 stdio 通道 |
