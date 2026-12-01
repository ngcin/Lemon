# M15 批⑮ —— 菜单信息架构与命令表（ADR-031 落地）

Status: **✅ 机器面 2026-12-01**（T1–T10 全落：验收 1–6 全过——结构快照 zh/en 逐项 / 命令表不变量 / 注入链等价 / 创建三处同源 / check_alignment 695 键 rc=0 / Manual 03 + 05 §2 + ADR-028 附录；单测 **36,677（+470）** · 绊线 36,300 · l0 **10/10** · l1 **51/51**（6m45s）· l2 `ci-daily` **rc=0**（回归 full 51/51 + bench-survivor fps≥65 + 金回放三档零失配）；[收口 DevLog](../../DevLog/2026-12-01-m15-b15-menu-command-table.md)（§2 追补拍板登记 · §3 注册序弃案与防线 · §4 分发等价性）；视觉并入统一窗口 §G；开工时 ADR-031 改「已采纳」；已提交代码 `6709251`，文档随本提交；WIP.md / user-windows.md 同文件携带 M9 squad 未提交条目，本批不入库（随 M9 批落账一并提交））——依据 [ADR-031](../../ADR/ADR-031-Editor-Menu-Architecture-And-Command-Table.md)（2026-12-01 用户逐项拍板 D1–D10，本批开工时改「已采纳」）· [M15.md](./M15.md) 批⑮。**开工追补拍板（2026-12-01 用户确认）**：ADR-031 D2「窗口」菜单目标结构逐项对账缺「控制台」（M4 冻结核心面板、窗口菜单是唯一重开入口，决策来源与 P1–P7 均未提移除）——判为表格笔误，**核心组收控制台 = 核心 6 面板**（层级/场景/游戏/检查器/资源/控制台）‖ 工具 6 项；收口 DevLog 登记 ADR D2 表格追补。

## 1. 目标与范围

按 ADR-031 D1–D10 落地（本批 = 其「验收判据」全部 6 条）：

- **D1/D2 结构**：7 顶层 = 文件 / 编辑 / 资源 / 实体 / **项目（新）** / 窗口 / 帮助；条目搬家（构建…、重新编译脚本 → 项目）与新增入口（复制/粘贴/复制实体/删除/Play/Pause/Step/创建 UI Document…）按 D2 目标结构逐项执行；「最近打开」→「最近项目」。
- **D3 命令表**：菜单与快捷键单一真源（稳定 ID + 文案键 + IconKind + chord + 可用条件 + 动作）；`BuildShortcuts` 内联分支改「查表 → 查可用 → 执行」；`WantTextInput` 早退与 `CapturesGlobalKeys`/`CapturesUndoKeys` 仲裁保留为分发前闸门，语义不变；不引容器/反射。
- **D4 菜单树数据化**：ImGui 仍是唯一渲染器；节点 kinds = 命令 / 子菜单 / 分隔线 / 开关（面板显隐）/ 动态列表（单选组「语言」按 D6 迁入首选项模态，不再是菜单树节点）；层级「创建」弹窗与空区右键引用同一组创建命令（P2 消重）。
- **D5 快捷键显示**：由 chord 生成显示串（macOS ⌘⇧⌥ / Windows Ctrl+Shift+Alt；Delete mac ⌫ / win Del）；文案表退场 `menu.save_scene_shortcut`（`menu.save_scene_fmt` 一并退为 `menu.save_scene` 纯文案）。
- **D6**：首选项留文件；「语言」迁入首选项模态（即时生效 + 即时持久化，沿用现「窗口 → 语言」语义）；Manual 03 两处「窗口 → 语言」改写。
- **D7**：资源菜单两行灰字退场——「问题 K」迁状态栏右段（编译段与 Play 胶囊之间，warn 色，K>0 才出现）；「项目：<路径>」删除不另开入口。
- **D8**：Dear ImGui Demo 移出菜单（`launch.demoWindow` 启动参数入口保留）。
- **D9**：菜单栏形态维持窗口内；命令表插槽按 D4（本批无系统菜单栏代码）。
- **D10**：「项目设置…」只建菜单项（置灰，动作与对话框另立批、依赖 M13 批①）；本批对 ADR-028 只增不改（收口时附录注记落位修订）。

**不做**（ADR「不做」节原文）：视图/调试/Editor/设置顶层；拆构建段；Win32 HMENU；自定义快捷键 UI；改菜单视觉（ADR-030 S1/P7 不动）；改任何现有快捷键绑定。

## 2. T0 预检（2026-12-01 实读）

| # | 事实 | 证据 |
|---|---|---|
| 1 | 菜单壳 `BuildMenuBar`（6 顶层即时模式手写，含资源灰字 / ImGui Demo / 语言子菜单）；快捷键 `BuildShortcuts`（WantTextInput 早退 + picker 门 + 双捕获仲裁 + 保存/打开/复制实体/复制/粘贴/删除/撤销/重做/Play + Q/W/E/R 工具键） | `Editor/App/EditorAppChrome.cpp:103-273`、`:711-800` |
| 2 | 层级「+ 创建」弹窗与空区右键是菜单「实体」段的复制粘贴两份（已漂移：弹窗多 UI Document）；UIDocument 选择模态在 `HierarchyPanel` 内（`uiDocPickOpen_`） | `Editor/Panels/HierarchyPanel.cpp:165-223`、`:313-331` |
| 3 | 面板注册表 `PanelRegistry::Entry{panel, open}` 无「组」属性；`CreateAllPanels` 11 面板注册序 = Hierarchy/Inspector/SceneView/GameView/AssetBrowser/Console/Profiler/Animation/AnimController/TilePalette/Package；AudioMixer 是 `audioMixerOpen_` 布尔（05 §3 冻结旁路形态）不在注册表 | `Editor/Panels/Panel.h:50-67`；`Editor/Panels/Panels.cpp:358-380`；`EditorAppChrome.cpp:239-267` |
| 4 | 单测链 `lemon-tests` 链接 `lemon-editor-core`（ImGui-free）；`Localization.cpp` 现编在 `lemon-editor`（json + Core/Log，无 ImGui 依赖）需下沉 core 才可 headless 消费 `tr()`；`IconKind` 在 `Tooling/IconKind.h`（ImGui-free，core 已编 IconCatalog） | `tests/CMakeLists.txt:14-27`；`Editor/CMakeLists.txt:23-36,95`；`Editor/Localization/Localization.cpp:1-15` |
| 5 | 冒烟/单测零引用顶层菜单键与 `hier.create*` 文案键（`testhooks::Stash` 矩形锚 ID 不锚文案）——顶层重组不牵动现有回归（与 ADR「后果·测试面」一致） | grep `hier.create|menu.save_scene|menu.imgui_demo|menu.language` 于 `Editor/App/`+`tests/`：仅生产代码消费 |
| 6 | `check_alignment.py`：zh/en key 集对齐 + 代码消费键（`tr/trFmt` 字面量）必须在并集 | `Editor/Strings/check_alignment.py` |
| 7 | 状态栏右段 push 序 = FPS/分辨率/缩放/编译/Play 胶囊（自右向左绘）；`EditorSettings.language` 已存在（批⑭ prefs 同文件 `~/.lemon/editor-settings.json`） | `EditorAppChrome.cpp:603-647`；`tests/engine/EditorTests.cpp:3027-3034` |
| 8 | 批⑭ 已提交（`b65b23a` + `761a3a4`），工作区剩 M9 线程文档改动，与本批零争用 | git log/status 2026-12-01 |

## 3. 设计决定

- **D-A 命令表分两层（可测性优先）**：
  - `Editor/App/CommandTable.h/.cpp` → **`lemon-editor-core`（ImGui-free）**：`Command` 纯元数据（`id / labelKey / IconKind / KeyChord / KeyGate`）+ `MenuNode` 树（kinds：Command/Submenu/Separator/PanelToggle/RecentList）+ `FormatShortcut`（D5 平台显示）+ 创建命令 ID 清单；chord 用自有 `KeyChord{mods, CmdKey}`（CmdKey 枚举只列现有键）。
  - `Editor/App/EditorCommands.h/.cpp` → **`lemon-editor`**：运行时接线 `FindRuntime(id)` = `{enabled, checked, action}`（按 index 与 `kCommands` 等长 `static_assert`，动作覆盖结构成立）；`ToImGuiChord`（imgui 常量映射，唯一 ImGui 触点）；`EditorApp` 方法抽取（复制实体 / 删除选中 / TogglePause / 创建空实体 / 创建精灵）。
- **D-B 闸门语义逐条还原**：分发前置 = `WantTextInput` 早退 + `picker_.IsOpen()` 全局门（与现 `BuildShortcuts` 同）；per-命令 gate：Ctrl+D/Delete = `EntityKeys`（`!panelCapturesKeys`），Ctrl+Z/Y = `UndoKeys`（`!panelCapturesUndo`），其余 None；可用条件按现守卫逐一搬（保存/打开/另存 `!playing_`；复制/粘贴 `!Playing()`；撤销/重做 `!Playing() && Can*`；新建/打开项目、构建 `!Playing()`；重建脚本 `host_ != nullptr`；新建脚本 = 项目根 + Game 工程探测；Play 无守卫（切换）；Pause/Step `playing_`；复制实体/删除无守卫——与现快捷键一致）。Q/W/E/R 工具键不进命令表（无菜单入口），留 `BuildShortcuts` 尾段原样。
- **D-C Play 切换命令**：chord Ctrl+P 动作 = Play↔Stop 切换（`tabFocusPending_` 语义保留）；菜单显示勾选 = `ctx_.Playing()`；Pause 动作抽 `EditorApp::TogglePause()`（工具栏按钮同源，含 ADR-015 挂起联动）。
- **D-D UIDocument 选择模态上移**：模态自 `HierarchyPanel` 上移 `EditorApp`（`BuildPickersAndModals` 段，`uiDocPickOpen_` 随迁）——「实体」顶层菜单与层级弹窗/右键调同一命令 ID，面板关着也能走通；层级侧三处创建入口全部改经 `DrawCommandMenuItem`（P2 消重，弹窗文案与菜单统一为命令 labelKey）。
- **D-E 窗口菜单**：注册表加「组」属性（`IEditorPanel::Group() → Core/Tool`，Tool = Animation/AnimController/TilePalette/Package/Profiler 五件覆写）；**顺序由菜单树显式驱动**（kWindowMenu 逐名列出 PanelToggle 节点 = D2 顺序，AudioMixer 注入工具组第 4 位；渲染器只查 `FindEntry`，不依赖注册序）；核心 6（含控制台，开工追补）‖ 分隔线 ‖ 工具 6；组头 = TextDisabled（`menu.window_core` / `menu.window_tools`）；AudioMixer 沿用 `audioMixerOpen_` + AssetAudio 图标。**登记（实施中二分实证）**：曾按 ADR「注册表驱动顺序」先做 `CreateAllPanels` 注册序调整（Profiler 后移）——`--smoke-tile` 确定性红（TilePalette 落为右栏 dock 非活动页签 → `tb.paletteFrame` 停更 → SceneView `tileMode` 全灭，写入四工具全废、读路假阳性；HEAD 复绿 + 仅 Group() 虚函数绿 + 仅重排红三点定位）。注册序与 dock 活动页签时序强耦合，**放弃重排**；「不手写顺序」的意图由树显式驱动等价达成（加面板 = 树 + 注册表两处，见收口 DevLog）。
- **D-F 文案表**（zh/en 同步，`check_alignment` rc=0 为闸）：
  - 新增 15 键：`menu.project`、`menu.copy`、`menu.paste`、`menu.duplicate`、`menu.delete`、`menu.play`、`menu.pause`、`menu.step`、`menu.create_ui_doc`、`menu.project_settings`、`menu.window_core`、`menu.window_tools`、`menu.save_scene`、`status.issues_fmt`。
  - 改值 1 键：`menu.recent_projects` zh「最近打开」→「最近项目」（en 已是 Recent Projects）。
  - 退场 9 键：`menu.save_scene_fmt`、`menu.save_scene_shortcut`、`menu.project_fmt`、`menu.assets_stat_fmt`、`menu.imgui_demo`、`menu.language`（chrome）；`hier.create_empty`、`hier.create_sprite`、`hier.create_ui_doc`、`hier.ctx_create_empty`、`hier.ctx_create_sprite`、`hier.ctx_create_ui_doc`（hierarchy，弹窗/右键改用命令 labelKey `menu.create_empty` / `menu.create_sprite` / `menu.create_ui_doc`）。
- **D-G 图标零新增**：批④ 纪律「各批只消费不新增」——复制/粘贴/项目设置用 `IconKind::Count`（列对齐位）；复制实体 = `Duplicate`、删除 = `Delete`、Play/Pause/Step = `Play/Pause/Step`、构建 = `Archive`、创建 UI Document = `AssetRml`。

## 4. 任务分解

| 任务 | 文件 | 内容 |
|---|---|---|
| T1 | `Editor/CMakeLists.txt` | `Localization.cpp` 下沉 `lemon-editor-core`（headless `tr()` 可入测） |
| T2 | `Editor/App/CommandTable.h/.cpp`（新，core） | D-A 元数据层：命令表 / 菜单树 / `FormatShortcut` / 创建命令清单（含禁用态 tooltipKey） |
| T3 | `Editor/App/EditorCommands.cpp`（新，exe；声明在 EditorApp.h——成员跨 TU 模式，无需独立头） | D-A 运行时层：三态接线 + `ToImGuiChord` + 方法抽取 + 无修饰 chord 的 `IsKeyPressed` 等价口径（smoke 注入链 Ctrl+Delete 保真） |
| T4 | `Editor/App/EditorApp.h` | 新方法/成员声明（`TogglePause` / `DuplicateSelection` / `DeleteSelection` / 创建命令 / `uiDocPickOpen_`） |
| T5 | `EditorAppChrome.cpp` | `BuildMenuBar` 改树驱动（D1/D2/D7/D8）；`BuildShortcuts` 改查表分发（D3，Q/W/E/R 留守）；状态栏问题段（D7）；首选项语言单选（D6）；UIDocument 模态上移（D-D） |
| T6 | `Editor/Panels/Panel.h`、`BuiltInPanels.h` | 「组」属性 + 五面板覆写（D-E；顺序由树驱动，注册序不动——重排实证 dock 脆性已弃，见 §3 D-E 登记） |
| T7 | `Editor/Panels/HierarchyPanel.cpp` | 弹窗/空区右键三入口改 `DrawCommandMenuItem`；UIDocument 模态移除（D-D/P2） |
| T8 | `Editor/Strings/{zh-CN,en}/{chrome,hierarchy}.json` | D-F 文案表；`check_alignment.py` rc=0 |
| T9 | `tests/engine/EditorTests.cpp` | 验收 1/2/4 单测：结构快照 zh/en、命令表 ID 唯一 / chord 不冲突 / 树命令 ∈ 表、创建命令消重 |
| T10 | 文档/门禁 | 批文件 Status / M15.md ⑮ 行 / Manual 03 / 05 §2 修订注记 / ADR-028 附录 / 收口 DevLog（含 ADR D2 追补登记）/ 统一走查清单 / WIP / AGENTS 指针；l0 / l1 / l2 |

## 5. 验收（机器面，ADR-031 §验收判据）

1. **结构快照单测**：菜单树展开 (菜单, 条目, chord) 逐项比对 D2 目标结构（窗口菜单按开工追补 = 核心 6）；zh / en 各一。
2. **命令表单测**：带 chord 的命令 ID 唯一；同一 chord 不被两个命令声明；树内命令节点 ID 全部命中命令表（动作覆盖 = 接线表与命令表等长 `static_assert` 结构性成立）。
3. **快捷键等价回归**：现有 smoke 的 Ctrl+S/O/D/Z/Y/P/Delete 注入链全部不变，`smoke-ui` 等回归步绿。
4. **消重断言**：「实体」菜单与层级创建弹窗/右键的创建命令来自同一注册（三 ID 同时命中命令表与「实体」子树）。
5. 门禁：l0 每次改完、l1 收尾、l2 批收口（`tools/gate.sh`）。
6. 文档：Manual 03 菜单栏段与「窗口 → 语言」两处改写；05 §2 修订注记；ADR-028 附录。

## 6. 视觉验收（用户窗口，并入统一清单）

菜单七顶层与条目 / 项目菜单 / 状态栏问题段 / 首选项语言单选 / 置灰「项目设置…」——截帧四要素并入统一走查清单新节（收口时登记）。
