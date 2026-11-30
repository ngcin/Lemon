# M15 批⑤ —— 框架 shell（菜单 / 工具栏 / 页签 / 状态栏 + 面板窗口样板）

Status: **✅ 机器面 2026-11-30**（尺寸 28/38/30/26 落地 · 工具栏三段 + Play 胶囊/横幅 · 状态栏三段 · 11 面板样板收敛 · `IconKind` 60 枚 · 单测 36,163（+5）· check_alignment 678/678 · l0 9/9 · l2 47/48（仅 nsi 环境红）· 金回放三档零重录；视觉验收并入统一窗口；已提交 `b1e83d1`（代码）/ `f2a71b4`（文档））——开工令 = 用户「继续批⑤ 开工」；依据 [M15.md](./M15.md) §1 ⑤ / §5 · [批⓪ 方案](./2026-11-29-b0-plan-and-schedule.md) §5 ⑤ · [ADR-030](../../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) S1 / D1–D3 / D10 / P5 / P7 / P8 · [text-parity-chrome.md](../../EditorUI/text-parity-chrome.md) · [prototype-shell.svg](../../EditorUI/prototype-shell.svg)。关键链：⓪ ✅ → ① ✅ → ② ✅ → ③ ✅ → ④ ✅ → **⑤ ✅** → ⑥。

## 1. 目标与范围

**目标**（M15.md ⑤ + ADR-030）：

- **语义尺寸落地**（ADR-030 S1）：菜单 **28** / 工具栏 **38** / 页签 **30** / 状态栏 **26**（设计 px × displayScale）。现状实测 = 24 / 34 / 24 / 30（`EditorAppChrome.cpp:653-687` + ImGui `MenuBarHeight/TabBarHeight = FontSize + 2×FramePadding.y`）。
- **工具栏三段**（原型 D2）：左 = 撤销 / 重做 / 保存（接线既有命令，保存带场景脏点）；中 = Play/Stop（带文字标签，78×28）+ Pause + Step，**永远屏幕正中**；右 = Layout 下拉（150×26）。Play 中追加「Play 中」胶囊（`status.play`）与行内 `banner.play_mode`。
- **Play 横幅行内、零重排**（P8）：放左段与中段之间的空档，accent、次级字号、窄窗省略号截断；不新增横幅行（Play 进出不改变面板区高度）。
- **页签调色 / 高度**（D3 / P5）：高度 30；颜色沿用批① `kTabOn/kTabOff`；形状残差（docking 页签画法）接受，不自绘。
- **状态栏分段**（D10）：左 = 场景名 + 脏点 · 项目名；中 = `status.mid_fmt`（选中 / 实体 / 精灵）；右 = FPS · 分辨率 · 缩放 · 编译 · Play 胶囊。
- **面板窗口样板统一**：标题 `tr("panel.x") + "###" + Name()` **11 处** + × 关闭回传 **18 处** → `Panel.h` 的 `BeginPanelWindow / EndPanelWindow` 单一实现（行为不变）。
- **菜单行内图标（P7，部分兑现）**：新增 `ui::MenuItemIcon` helper（`MenuItemEx` 图标列 + 纹理贴图，不动 ID / 命中）；本批只接**主菜单动作项**（图标键均已存在或本批补的 5 枚），层级 / 检查器右键菜单随 ⑧ / ⑨ 自绘批用同一 helper 接入（避免改两文件两遍）。
- **文案**：新增 `tool.play_label` / `tool.stop_label` / `status.mid_fmt`；本批渲染到的 chrome 键按 text-parity 目标值落 zh / en（其余键留 ⑫）。

**不做**：面板布局重排 / 默认停靠（D12）；页签自绘（P5 形状残差接受）；层级 / 检查器右键菜单图标（⑧ / ⑨ 接入）；`Engine/` 改动；vtable；新第三方；菜单快捷键表（M14 批④）；About / Audio / Sweep / Wizard 文案（⑫）。

## 2. T0 预检（2026-11-30 实读；HEAD `f3a5e8d` + 未提交 docs）

| # | 事实 | 证据 |
|---|---|---|
| 1 | 现状尺寸：菜单 = `FontSize 22 + FramePadding.y 1×2 = 24`；工具栏 child = `GetFrameHeightWithSpacing()+4 = 34`；页签 = 同菜单公式 24；状态栏 child = `24+6 = 30` | `EditorAppChrome.cpp:653-654,666,680-687`；`imgui.cpp:8222`；`imgui.cpp:20048`；`Theme.h:21-23` |
| 2 | **Play 横幅确实被挤出子窗口**：现状 `BuildToolbar()` 末尾 Layout 下拉右对齐后 `SameLine()` 接横幅；基线截帧 Play 态工具栏只有居中传输键 + 右端布局，`PLAY MODE` 文本不可见 | `EditorAppChrome.cpp:294-301,656-661`；`/tmp/m15-b5-baseline/before-play-zh.png`（顶栏裁切目检） |
| 3 | 传输键现状 = 3×`IconButton`（26×24）纯图标居中；Pause/Step 用 `BeginDisabled(!playing)`；Play/Stop 同一键切 IconKind + 底色 | `EditorAppChrome.cpp:249-292` |
| 4 | 状态栏现状 = 一行：场景名 + 脏点 + `status.info_fmt`（DPI/px/fps/选中/资源/CJK）+ Play + 无项目 + 编译；无项目名 / 实体数 / 中段 | `EditorAppChrome.cpp:431-466`；`chrome.json:55-59` |
| 5 | 面板样板：11 个面板各自拼标题（Console / Hierarchy / Inspector / Scene / Game / Assets / Animation / AnimController / TilePalette / Profiler / Package）；`winOpen` + `ClosePanel` 两段式回传共 18 处 | `Panels.cpp:28-36`、`HierarchyPanel.cpp:112-122`、`InspectorPanel.cpp:1178-1186`、`ViewportPanels.cpp:165-175,1214-1224`、`AssetBrowserPanel.cpp:281-300`、`AnimationPanel.cpp:2942-2953`、`AnimControllerPanel.cpp:1561-1574`、`TilePalettePanel.cpp:741-748`、`ProfilerPanel.cpp:22-30`、`PackagePanel.cpp:40-51` |
| 6 | 图标目录 55 枚；ICONS 已有 `save / undo / redo / close / archive` 五键但无 `IconKind`；单测硬断言 55 | `IconKind.h:11-70`；`IconCatalog.cpp:12-30`；`icon-map.md` 未消费键表；`EditorTests.cpp:2970` |
| 7 | `MenuItemEx` 在 `imgui_internal.h` 公开，带 icon 文本列（`DeclColumns` 锁列，标签自动缩进）；可用于「预留列 + 纹理贴图」不动 ID / 命中 | `imgui_internal.h:3767`；`imgui_widgets.cpp:9696-9716` |
| 8 | 主菜单全部 28 个动作项在 `BuildMenuBar()` 单函数内；层级 / 检查器右键菜单在各自面板（本批不动） | `EditorAppChrome.cpp:89-237` |
| 9 | 测试钩子只覆盖 Layout 下拉（`layout.combo` 等）与面板探针；传输键 / 菜单无钩子 → 工具栏重排不折 smoke 注入 | `EditorAppChrome.cpp:322-383`；`EditorAppSmoke.cpp:1331-1362` |
| 10 | 冒烟基线：`--smoke --frames 120` PASS（zh / en 截图已留 `/tmp/m15-b5-baseline/`）；`--play` 需临时保留 Play 态才能截末帧（验证后已撤除） | 本批 T0 实测 |

**结论**：无阻塞未知项。三个实现要点 = ① 菜单 / 页签高度靠**局部 PushStyleVar(FramePadding)**（ImGui 公式只有这一条杠杆），工具栏 / 状态栏用**显式 child 高度**；② 面板样板收敛为 helper，行为逐项等价；③ 菜单图标用 `MenuItemEx` 图标列，不改 `MenuItem` 调用语义。

## 3. 设计决定

- **D1 高度杠杆**：菜单 = `PushStyleVar(FramePadding, (kPad, (kMenuH×k − FontPrimaryPx)/2))` 包住 `Begin("##LemonEditor")` + `BuildMenuBar()`（文本基线同步居中）；页签 = 同法包住 `DockSpace(...)`（`DockNodeCalcTabBarLayout` 在当前 style 下取高）；工具栏 / 状态栏 = `BeginChild` 显式 `kToolbarH / kStatusH`，内距补足控件行。
- **D2 工具栏布局**：左段图标按钮（图标 16 → 按钮 24×22，`y = (38−22)/2`）；中段组宽 = `78 + 8 + 24 + 8 + 24`，`SetCursorPosX((avail−groupW)/2)`，组底 `kTitleBg` 圆角衬底；右段 Layout 下拉 `150×26`。Play 胶囊贴中段右侧（不参与居中计算，过窄隐藏）。Play/Stop 按钮 = 自绘图标 + 主字号标签（新键 `tool.play_label/stop_label`）。
- **D3 横幅（P8）**：Play 时在左段尾与中段头之间 drawlist 写 `banner.play_mode`（次级字号、`kAccent`、`AddText` + clip rect，尾部省略号）；可用宽 < 8em 时整段隐藏。**不**用 `SameLine`（现状缺陷根因）。
- **D4 状态栏**：左（主字号场景名 + 脏点 + `·` + 次级项目名，或红字 `status.no_project`）；中（`status.mid_fmt`，次级，居中，过窄隐藏）；右（次级，自右向左：`{fps} FPS` / `{w}×{h}` / `{scale}×` / `status.last_build_fmt` / `status.compiling` / Play 胶囊）。`status.info_fmt` 退役（双 locale 同步删）。实体数 = `ctx_.ActiveScene().AliveCount()`。
- **D5 面板窗口 helper**：`Panel.h` 增 `PanelTitleKey` / `PanelWindowTitle` / `BeginPanelWindow(EditorApp&, const char*, ImGuiWindowFlags = NoCollapse)` / `EndPanelWindow(EditorApp&, const char*)`；helper 内完成 Begin、× 关闭 → `ClosePanel`、Begin=false 时 End。11 面板改 `if (!BeginPanelWindow(...)) return;` … `EndPanelWindow(...)`；探针 / 自定义 flags / AssetBrowser 零内距在 helper 外保持原位。
- **D6 图标**：`IconKind` 追加 `Save / Undo / Redo / Close / Archive`（55 → **60**，键 = ICONS `save/undo/redo/close/archive`）；`IconCatalog.cpp` 表尾追加；单测计数 60；`icon-map.md` 主表 + 计数更新。工具栏用前三枚；菜单用五枚。
- **D7 菜单图标（P7 部分）**：`Icons.h` 增 `MenuItemIcon(EditorApp&, IconKind, label, shortcut, selected, enabled)`（及 `bool*` 重载）：`MenuItemEx(label, "    ")` 预留图标列 → 依 `window->DC.MenuColumns` 列位贴纹理；`IconKind::Count` = 只预留不贴（同菜单列对齐）。主菜单动作项接入；**不动**层级 / 检查器（⑧ / ⑨ 用同一 helper）。
- **D8 文案**（本批渲染面，双 locale 同批）：
  - 新增 `tool.play_label`（播放 / Play）、`tool.stop_label`（停止 / Stop）、`status.mid_fmt`（选中 {0} · 实体 {1} · 精灵 {2}）。
  - 按 text-parity 目标改：`menu.gameobject` 实体/Entity、`menu.package` 构建…/Build...、`tool.play/stop/pause/step`、`layout.tooltip`、`status.play` Play 中/Playing、`status.no_project`、`status.compiling`、`status.last_build_fmt`（去前导 `| `）、`banner.play_mode`。
  - 退役 `status.info_fmt`（两 locale 删除；无其他消费）。
- **D9 页签**：只改高度与既有色；不改 ImGui 页签形状 / 关闭按钮画法（P5）。

## 4. 任务分解

| 任务 | 文件 | 内容 |
|---|---|---|
| T0.5 | — | 基线截帧 `/tmp/m15-b5-baseline/`：edit zh/en + Play zh（临时保留 Play 态，已撤）；横幅裁切结论入 §2 #2 |
| T1 | `Editor/Panels/Panel.h`、`Editor/Panels/Panels.cpp`、11 个面板 `.cpp` | D5 helper + 全量切换（标题 / 关闭回传）；`PanelTitleKey` 从 Chrome 迁入 |
| T2 | `Editor/Tooling/IconKind.h`、`IconCatalog.cpp`、`Icons.h`、`EditorTests.cpp`、`docs/EditorUI/icon-map.md` | D6 五枚 + `MenuItemIcon` helper + 单测 60 |
| T3 | `Editor/App/EditorAppChrome.cpp` | D1 菜单 28 / 页签 30；D2 工具栏重排；D3 横幅；D4 状态栏；D7 主菜单图标 |
| T4 | `Editor/Strings/{zh-CN,en}/chrome.json` | D8 新增 / 改值 / 退役；`check_alignment` |
| T5 | — | 构建 + l0；定向冒烟：basic smoke / smoke-close ×2 / smoke-ui / smoke-assets / smoke-anim / smoke-tile；zh/en + Play 截帧对照；`check_alignment` |
| T6 | `docs/EngineDesign/05-Editor.md`、`docs/DevLog/2026-11-30-m15-b5-framework-shell.md`（新增）、本文件、`M15.md`、`WIP.md`、`AGENTS.md`、`docs/Agents/milestone-status.md` / `user-windows.md`（如适用） | 落账：尺寸实测、横幅修复、样板收敛计数、残差登记 |
| T7 | — | l1（按改动面：Editor 全域 + smoke 族）→ l2（`ci-daily.sh` 全量，nsi 环境红除外）；金回放三档零重录 |

## 5. 验收判据

- 尺寸：1× 截帧菜单 / 工具栏 / 页签 / 状态栏高度 = **28 / 38 / 30 / 26**（像素行高可量）；2× Retina 下同比例。
- 工具栏：编辑态左段三键可达（撤销 / 重做灰显随栈、保存脏点）；Play/Stop 带标签且居中；Play 中 Pause/Step 可用、胶囊与横幅出现；窄窗（≤ 1100px）横幅省略、组不越界。
- 状态栏：左 / 中 / 右三段信息与 text-parity 目标一致；无项目红字；编译 / 上次编译 / Play 胶囊状态可辨。
- 面板：11 面板 × 关闭后 Window 菜单可重开；标题随语言切、窗口身份不漂；smoke-ui / smoke-assets / smoke-anim 探针不回归。
- 菜单：主菜单动作项图标列对齐、快捷键右对齐、勾选态 / 禁用态不丢；smoke-ui 菜单注入面无变化。
- 门禁：`check_alignment` 全绿；`Engine/` 零 diff；单测 36,158 → +5（60 图标计数）；金回放三档 mismatches=0；l2 除 nsi 环境红外全绿。

## 6. 风险与让位

- **R1 菜单栏高度与文本基线**：`MenuBarHeight` 只在 `Begin` 时取 style，Push/Pop 必须包住 Begin + 菜单绘制；只包 Begin 会文本贴顶（预检明确）。
- **R2 工具钩子**：Layout 下拉的 `layout.*` 矩形钩子必须保留名称与「关闭态 stash」位置，否则 smoke-ui K 段假红。
- **R3 页签样式 Push 作用域**：只包 `DockSpace`，避免面板内控件高度（FramePadding）全变。
- **R4 P7 让位**：菜单图标为批⑤ 首个让位件；若菜单列对齐在实机上出现一帧抖动 / 列宽异常，按 ADR-030 撤掉主菜单接入（helper 保留），DevLog 登记。
- **R5 状态栏宽度**：三段在窄窗重叠时按「右 > 左 > 中」保留顺序，中段先隐藏；1600×900 默认面不触发。

## 7. 实测与收口

- **构建**：Release 增量通过；`Engine/` 零 diff；vtable 零新增。
- **单测**：**36,163** checks（+5 = 新图标种自检）· ctest 4/4。
- **冒烟**：basic smoke / smoke-close clean+dirty / smoke-ui / smoke-assets / smoke-tile / smoke-tilemap / smoke-ysort 绿；smoke-assets l0 首跑因并行负载成簇红、隔离复跑绿。
- **smoke-drag 重锚**：视口高度 −10px 后旋转断言 `−1.647 vs −1.571`（容差 0.06）红；弧心改 `WorldBoundsOf` 同源 + 容差 0.10 rad（2× 屏注入 1 点 ≈ 1.47 世界单位量化），重跑绿。
- **i18n**：`check_alignment` **678/678**；`text-parity.check.mjs` rc=0（941 键；chrome 108/12/1/0/121）。
- **门禁**：l0 首跑 7/9（上述 smoke-drag + smoke-assets 负载抖动）→ 定向全绿 → **终跑 l0 9/9**；l1 首跑 39/41（nsi + final-acceptance fps 单点，隔离复跑 53fps 绿）；**l2 47/48（唯一红 = nsi 环境；final 复跑绿）+ 金回放三档 PASS=3**。
- **截帧**：`/tmp/m15-b5-baseline/`（before edit/play zh、edit en）· `/tmp/m15-b5-after/`（after edit zh/en、play zh/en、menu open zh）；Play 横幅裁切实证 + 修复后完整显示，菜单图标列对齐。
- **残差**：页签形状 / 关闭 × = ImGui 内建（P5 接受）；层级 / 检查器菜单图标随 ⑧⑨；chrome 剩余 12 键文案留 ⑫；`menu.assets_stat_fmt` 重点键仍留旧文案待 ⑫。
