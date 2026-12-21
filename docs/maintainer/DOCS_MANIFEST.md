# 文档同步清单

按改动范围逐项核对，仅记录 AHKDeck 已有模块与验证能力。本文是人工检查清单，不是自动门禁。

| 文档 | 职责 / 同步时机 |
|---|---|
| [README.md](../../README.md) | 产品介绍、使用与构建入口；启动方式、平台或依赖变化时更新 |
| [assets/image/main-window.png](../../assets/image/main-window.png) | README 的主窗口截图；当前已是 m258 纯管理器界面（视图/脚本/设置/帮助菜单、无运行列与可见编辑/控制台），菜单或列表布局再变化时替换 |
| [HISTORY.md](HISTORY.md) | 版本更新历史；每次发版在顶部追加小节，旧内容不改，`update.json` 的发布说明取自对应小节 |
| [目录结构说明.md](目录结构说明.md) | 目录、文件职责与依赖；新增、删除、迁移模块或测试时更新 |
| [宿主开发指南.md](宿主开发指南.md) | 修改流程、线程边界、验证范围；开发方式与门禁变化时更新 |
| [待办.md](待办.md) | 宿主侧待实现/待决策事项（含内部分支、未决项、`.plan` 引用）；**维护者文档，不随包发行**——随包文档一律放 `docs/` |
| [src/core/README.md](../../src/core/README.md) | 基础逻辑职责；数据模型、编码、策略接口变化时更新 |
| [src/engine/README.md](../../src/engine/README.md) | 会话 API、内核生命周期和日志；错误路由、退出或日志位置变化时更新 |
| [src/agent/README.md](../../src/agent/README.md) | 工具接口与 MCP 接入；工具定义、协议或连接生命周期变化时更新；m258 WorkingCopy/`save_script` 口径必须同步 |
| [src/ui/README.md](../../src/ui/README.md) | 当前交互、控件职责与线程接线；菜单、布局、共享控件变化或 m258 可见编辑/控制台移除口径变化时更新 |
| [tools/build/build_readme.md](../../tools/build/build_readme.md) | 构建步骤、开关、输出路径；构建脚本变化时更新 |
| [tools/build/打包清单.md](../../tools/build/打包清单.md) | 发行包白名单、禁包项与打包步骤；入包文件或压缩工具变化时更新 |
| [test/ui_gate/README.md](../../test/ui_gate/README.md) | UI 冒烟入口；测试步骤或参数变化时更新 |
| [THIRD-PARTY-NOTICES.md](../../THIRD-PARTY-NOTICES.md) | 第三方来源、许可与分发义务；依赖或补丁变化时更新 |
| [tools/patches/AutoHotkey-v2.0.31/README.md](../../tools/patches/AutoHotkey-v2.0.31/README.md) / [tools/patches/fltk-1.4.5/FLTK_PATCHES.md](../../tools/patches/fltk-1.4.5/FLTK_PATCHES.md) | 现行补丁范围、理由与验证；修改第三方补丁时更新 |
| [docs/](../../docs/) 发行文档集 | 随 exe 发行的 AI/用户文档：UI规范 / UI组件手册 / UI踩坑 / 脚本开发流程 / 开发指南（脚本仓库同步副本）/ MCP接入 / MCP界面量测 / 使用说明.html / help-index.json（生成器产物）；改动任一主题时同步对应文件；m258 后 MCP接入须写 WorkingCopy/外部只读/`save_script`，不得再写用户保存编辑区 |

核对依据：目标与测试注册看 `CMakeLists.txt`，流水线看 `tools/build/*.bat`，依赖看 `tools/build/deps.txt`，行为看对应实现。维护者文档使用相对路径；随包同步副本例外，允许指向脚本仓库的绝对链接；事实数量须标日期并与真源同步。不记录密钥或本机路径，不写未经实测的性能及全覆盖承诺。
