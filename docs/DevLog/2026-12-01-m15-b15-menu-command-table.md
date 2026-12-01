# M15 批⑮ 收口 —— 菜单信息架构与命令表（ADR-031 落地）

- 日期：2026-12-01。批文件 = [2026-12-01-b15-menu-command-table.md](../Plans/M15/2026-12-01-b15-menu-command-table.md)；依据 = [ADR-031](../ADR/ADR-031-Editor-Menu-Architecture-And-Command-Table.md)（同日用户逐项拍板 D1–D10，开工时改「已采纳」）。
- 状态：**✅ 机器面收口 2026-12-01**（验收判据 1–6 全落；视觉验收并入[统一走查清单 §G](../Plans/M15/2026-11-30-walkthrough-m15.md)）。

## 1. 落地清单（对照 ADR-031 决策点）

| 决策 | 落地 |
|---|---|
| D1 七顶层 | 文件 / 编辑 / 资源 / 实体 / **项目（新）** / 窗口 / 帮助，顺序固定；结构快照单测 zh/en 各一逐项锁定 |
| D2 条目归属 | 搬家（构建…、重新编译脚本 → 项目）+ 新增入口（复制/粘贴/复制实体/删除/Play/Pause/Step/创建 UI Document…）+「最近打开」→「最近项目」全部落地；快捷键绑定零改动（带 chord 命令恰 9 条 = 原集合） |
| D3 命令表 | `Editor/App/CommandTable.{h,cpp}`（core，ImGui-free 纯数据：28 条命令元数据 + 菜单树 + `FormatShortcut`）+ `Editor/App/EditorCommands.cpp`（exe，EditorApp 成员三态接线 + `ToImGuiChord` + `DispatchCommandShortcuts`）；`BuildShortcuts` 内联分支退役，Q/W/E/R 留守（无菜单入口不进表） |
| D4 树数据化 | `BuildMenuBar` = `DrawMenuNodes(MenuTree())` 树驱动；kinds = Command/Submenu/Separator/Label/PanelToggle/RecentList；**创建三件消重**：「实体」菜单 = 层级「+ 创建」弹窗 = 空区右键，三处经 `DrawCommandMenuItemById` 调同一命令表（P2 闭环） |
| D5 显示格式化 | macOS `⌘S`/`⌫`、Windows `Ctrl+S`/`Del` 由 chord 生成；`menu.save_scene_shortcut`（及 `menu.save_scene_fmt`）退场 |
| D6 语言迁首选项 | 首选项模态新增语言单选（即时生效 + 即时持久化，沿用原语义）；Manual 03 两处「窗口 → 语言」改写 |
| D7 状态灰字移出 | 「项目：<路径>」删除；「问题 K」迁状态栏右段（编译段后、Play 胶囊前，警示色，K>0 才出现） |
| D8 Demo 移出 | 菜单不再暴露 Dear ImGui Demo；`launch.demoWindow` 启动参数入口保留 |
| D9 形态延后 | 窗口内菜单不变；命令表插槽 = 树 + 命令表纯数据，渲染器唯一依赖面（本批零系统菜单栏代码） |
| D10 项目设置 | 「项目 → 项目设置…」菜单项建出并置灰（动作随专批，依赖 M13 批①）；[ADR-028](../ADR-028-Viewport-And-Design-Resolution.md) 尾部附录登记 D9 落位修订（原文不改） |

## 2. 开工追补拍板（用户 2026-12-01）

- **窗口菜单核心组收控制台**（核心 6）：ADR-031 D2 目标结构逐项对账缺「控制台」（M4 冻结核心面板、窗口菜单唯一重开入口，决策来源与 P1–P7 均未提移除）——判为表格笔误；快照单测按核心 6 编码。**ADR D2 表格追补登记于本节**（原文不改）。

## 3. 实施中定位记录：注册序调整弃案（防线登记）

- 现象：`--smoke-tile` 确定性红——写入四工具（笔刷/矩形/洪水/擦除）全废、Undo 连锁红；「取色 OK」为假阳性（kTileWall 系矩形段程序化预选）。
- 三点定位：HEAD 复绿 → 仅「Group() 虚函数」绿 → 仅「`CreateAllPanels` 注册序调整（Profiler 后移）」红。机理 = 注册序与 dock 活动页签时序强耦合：TilePalette 落为右栏非活动页签 → `TilePalettePanel::OnGui` 早退 → `tb.paletteFrame` 停更 → SceneView `tileMode` 全灭（写入路径全废、面板内 ForTest 直调助手照常绿，故大半断言假阳/真阴混合）。
- 处置：**放弃注册序重排**（`Panels.cpp` 不动）；窗口菜单顺序由菜单树显式驱动（kWindowMenu 逐名列出 = D2 顺序），「不手写顺序」的意图等价达成；`Group()` 虚函数保留为分组语义属性。**防线** = 结构快照单测把窗口菜单逐行钉死（含 AudioMixer 注入位），后续加面板两处同步（树 + 注册表），漏一即单测红。
- 教训（对齐「同类缺陷二次出现 = 流程故障」）：改动面板绘制序/dock 布局的批次必须带 `--smoke-tile`（tileMode 依赖跨面板帧戳，是注册序回归的最灵敏探针）。

## 4. 分发等价性（验收 3）

- 闸门逐条还原：`WantTextInput` 早退、`picker_.IsOpen()` 全局门、`CapturesGlobalKeys`（Ctrl+D/Delete = EntityKeys 位）、`CapturesUndoKeys`（Ctrl+Z/Y = UndoKeys 位）语义不变；可用条件按原守卫逐一搬（见 `CommandEnabled` 注释对账表）。
- **无修饰 chord 退回 `IsKeyPressed` 口径**（忽略修饰键）：smoke 注入链的 Ctrl+Delete（原 `IsKeyPressed(ImGuiKey_Delete)` 语义）逐位保真；带修饰 chord 走 `IsKeyChordPressed`（mods 精确匹配，与原一致）。首轮实现曾统一走 `IsKeyChordPressed` 致 smoke-ui `del=0`——由验收 3 的注入链兜底抓到，修正后等价。

## 5. 文案表对账（check_alignment rc=0，695 消费键）

- chrome 新增 15：`menu.project / menu.copy / menu.paste / menu.duplicate / menu.delete / menu.play / menu.pause / menu.step / menu.create_ui_doc / menu.project_settings / menu.window_core / menu.window_tools / menu.save_scene / pref.language_label / status.issues_fmt`；改值 1：`menu.recent_projects`（zh「最近项目」）；退场 6：`menu.save_scene_fmt / menu.save_scene_shortcut / menu.project_fmt / menu.assets_stat_fmt / menu.imgui_demo / menu.language`。
- hierarchy 退场 6：`hier.create_empty / hier.create_sprite / hier.create_ui_doc / hier.ctx_create_empty / hier.ctx_create_sprite / hier.ctx_create_ui_doc`（弹窗/右键改用命令 labelKey，P2 消重一并清死键）；`hier.ui_pick_*` 三键随模态上移继续使用。
- 图标零新增（批④ 纪律）：复制/粘贴/项目设置 = `IconKind::Count`（列对齐位）。

## 6. 门禁（机器面）

- 单测 **36,677（+470）**：结构快照 zh/en 七顶层逐项、命令表不变量（ID 唯一 / chord 不冲突 / 树命令 ∈ 表 / 既有绑定逐条在位 / 带 chord 恰 9 条）、创建三处同源、D5 显示串抽查；绊线 35,800 → **36,300**。`Localization.cpp` 下沉 `lemon-editor-core`（ImGui-free，headless `tr()` 可入测）。
- l0 **10/10**；l1 **51/51**（6m45s，注册序弃案后全绿）；l2 `ci-daily` **rc=0**（回归 full + bench + 金回放三档零重录）。
- 验收 2 的「有菜单入口的命令都有动作」= 结构性成立：`kCommands` 与运行时接线同文件对账（`CommandExecute` 尾部 `LEMON_ASSERT` 未接线即响亮）+ 单测锁 28 条总数。

## 7. 后续

- 视觉验收 = [统一走查清单 §G](../Plans/M15/2026-11-30-walkthrough-m15.md)（七顶层观感 / 分组 / 语言切换，用户窗口）。
- 「项目设置…」专批：依赖 M13 批①（开工令仍待用户）。
