# M15 批⑩ —— 动画面板（文案落地 + 右区重排 → 胶片带 / 左列套皮）

Status: **🚧 开工 2026-11-30**——依据 [M15.md](./M15.md) §1 ⑩ · [批⓪ 方案](./2026-11-29-b0-plan-and-schedule.md) §5 ⑩ · [ADR-030](../../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) D-⑩ / D-⑬ · [text-parity-anim.md](../../EditorUI/text-parity-anim.md) · 原型 [`animation.mjs`](../../EditorUI/animation.mjs)。执行 = 主会话任务书 + `deepseek-implementer`（独立 worktree `build/worktrees/m15-b10`，detached @ `fa08f16` + 图标预置 + 文案预落），主会话逐行审核。**分两步串行**：**⑩a**（文案随动 + 右区）→ **⑩b**（胶片带帧格 + 左列 + 右键菜单图标，另发任务书）。砍单口径：ADR-030「批⑩ 像素级 → 降为套皮」。

## 1. 目标与范围

- **文案**：`anim.*` 改文案 **73 键** + 删除 **1 键**（`anim.set.footnote`，归用户手册动画章）+ 新增 **4 键**（⑩a：`anim.frame.count_fmt` / `anim.frame.strip_shortcuts` / `anim.empty_title` / `anim.play.shortcut_hint`）；⑩b 再用 `anim.set.header` / `anim.set.count_fmt` / `anim.frame.append_cell`。语言包值由**主会话脚本**从对照表直接写入（`anim.json` 写回格式逐字节兼容，78 键），子智能体只改代码。`anim.lint.*` 5 键文案与 `animctrl.*` 归 ⑪（对照表在 animctrl 表；⑪ 排在本批之后串行——`anim.json` 共用）。
- **右区（⑩a）**：只读横幅改蓝色（M4.7 D3：Play 走蓝）；帧操作行重排 + 保存键脏态强调；传输键图标与预览信息 13px；事件 chips 胶囊化；帧列表头三段；无目标空态。
- **胶片带 + 左列（⑩b）**：段行（44 高、选中 = `kSelectRow` 底 + 2px 左条、名称 16 / 元信息 13、行尾脏点）；集名框 / 搜索框带图标；「N 段」计数；帧格（底 / 描边 / 两位帧号 13px / 尾部「追加」虚线格）；帧 / 段右键菜单与加帧下拉接 `ui::MenuItemIcon`。
- **不做**：大窗 / 停靠切换钮与 `anim.big_window` / `anim.dock`（引擎无此控件——新增控件属功能面；D-⑩「大窗默认尺寸不改」）；面包屑（集名 / 段名已在左列，不重复）；底部紧凑 / 大窗两套布局（现状按可用宽度分两档，维持 D-⑩）；衬底棋盘格；命中高亮等原型交互。

## 2. T0 预检（HEAD `fa08f16`；2026-11-30 只读侦察 + 主会话实读）

| # | 事实 | 证据 |
|---|---|---|
| 1 | 类定义在 `BuiltInPanels.h:509-835`（无独立头）；全文件无 `BeginTable` / `CollapsingHeader` / `TreeNodeEx`；帧网格即「胶片带」，底部属性行已退役 | Explore 2026-11-30 |
| 2 | `OnGui :2939-3027`；右区 `DrawRightArea :2889-2937`；帧工具条 `DrawFrameToolbar :2250-2319`；预览条 `DrawPreview :2321-2411`；事件 chips `DrawEventRow :2416-2514`；胶片带 `DrawFilmstrip :460-658`；左列 `DrawLeftColumn :1480-1686` | `AnimationPanel.cpp` |
| 3 | 只读横幅 = 一行黄字 `TextColored(kTextWarn, anim.play.readonly_banner)`；原型 = 蓝色 `playBanner()` 高 30 | `:2893-2894`；`ui.mjs:262-267` |
| 4 | 保存键 = `Button(common.save)`，仅随 ro 整体灰显，无脏态强调；原型 `saveButton()` 66×24，`dirty && !ro` 才给 accentDim 底 + accent 描边 + 右上脏点 | `:2282-2285`；`animation.mjs:129-136` |
| 5 | 传输键：回起点借用 `IconKind::Stop`、上一帧 = `Step` 镜像、下一帧 = `Step`、播放 = `Play/Pause`（active 才 accentDim）；原型 `start / chevL / play（恒 accentDim）/ chevR` | `:2332-2356`；`animation.mjs:162-173` |
| 6 | 预览信息两行主字号 `TextDisabled`；`setDirty_`（`BuiltInPanels.h:802`）只写不读 | `:2389-2409` |
| 7 | 帧工具条现状一行：加帧 → 保存 → 复制帧 → 删除帧 → fps → 循环 →（裸 clip）名称；「保存提前」= 窄窗溢出时保命键先活（v3.2 注记） | `:2254-2318` |
| 8 | 帧列表头 = `-##zoomout` / `+##zoomin` 两个 `SmallButton` + `TextDisabled(anim.frame.strip_header)`；`anim.frame.ctx_delete` 的 "(Del)" 仍嵌在文案里 | `:2918-2924`；`:557` |
| 9 | 事件 chips = `SmallButton` + `×` `SmallButton`，流式折行、32 截断；右键与 × 钮同口径 ro 门（review F8） | `:2416-2514` |
| 10 | 冒烟：`--smoke-anim` 五挂点（`EditorAppSmoke.cpp:1531-2720`）；面板钩子 `animpanel.skip/begin`、`sheetpick.*`（6）、`animset.*`（2）、`clipcreate.ok`；帧格必须保持交互件（`:495` 取 `GetItemID()`）；`sheetpick.win` 与 `sheetpick.replace` 同帧登记（`:1149-1151`） | Explore |
| 11 | 图标：`IconKind::Start` 已由主会话预置（65 枚）；`Back`（= chevL；flipX = 右）/ `Close` / `Save` / `Add` 既有 | `Tooling/IconKind.h`；[icon-map.md](../../EditorUI/icon-map.md) |
| 12 | 语言包：`anim.json`（zh-CN / en）在 worktree 内已由主会话脚本预落（`parity_tool.py apply`，78 键；核对 applied=77 / unapplied=4 `anim.lint.*` / retired=1）——**`anim.set.footnote` 已删，代码引用须同步移除**，否则 `check_alignment` 红 | 本批 §4 |

## 3. 设计决定（⑩a）

- **D1 文案随动**：语言包值 = 对照表目标值（已写入）；代码三处随动——① 删脚注行渲染（`anim.set.footnote`，左列状态行 `:1676-1683` 的 else 分支）；② 帧右键「删除帧」改 `MenuItem(label, "Del")`（快捷键右对齐，裁决点 ③）；③ 帧列表头改「标题 + 快捷键短提示 + 帧数」三段（D6）。
- **D2 只读横幅**：通栏高 30、圆角 3、底 = `kAccentDim` α0.55（原型 `#243444` 的 token 派生近似，不新增 token）、accent 圆点半径 3（x = 12）、文字 13px `kTextBright`（x = 24）；其后 `Dummy(0, 30)`。钩子 `anim.banner`。
- **D3 帧操作行**：`av::BeginBar(36, true)` 单行。左起：`添加帧 ▾`（`av::ToolButton`，**不带图标**——语言包值 `"+ 添加帧"` 自带「+」，原型是图标 + 无前缀文字，两害相权取文字；改语言包留批⑫；保留下拉箭头、最窄 100；启用时主按钮 `kAccentDim` 底）→ `复制帧` → `删除帧` → `av::BarSeparator()` → `fps`（13px `kTextDim` 标签 + 宽 50 `DragInt("##fps")`）→ `循环`（宽 84 `Combo("##loop")`）→（裸 clip）`名称`（13px 标签 + 宽 80 `InputText("##clipname")`）；fps / 循环 / 名称随 ro 灰显（现状语义）。**保存**：图标 `IconKind::Save` + 文字 `common.save`，66×24；`dirty_ && !ro` = `kAccentDim` 底 + 1px `kAccent` 描边 + 右上 `kTextWarn` 脏点，否则 `kBgMid` 底 + 1px `kBorder`；ro 灰显（`InvisibleButton("##animsave")` 外 `BeginDisabled(ro)`）；tooltip 二选一不变。位置：右区可用宽 ≥ 640 时右对齐；不足则紧跟在「删除帧」之后（保命键先活）。弹层名 `##addframe` 不变。钩子 `anim.addframe` / `anim.save`。
  - **审核修订（2026-11-30）**：共享件 `av::BarSeparator`（`Editor/Tooling/AssetView.cpp`）旧实现把线画在条行下方（`Dummy` 后取 `GetCursorScreenPos` = 下一行行首），首个消费者本批实测不可见——主会话改为取 `GetItemRectMin()` 并在收尾 `SameLine` 回条行；本批是该 helper 的首个（也是当前唯一）调用方。
- **D4 传输与预览**：传输四键（ID / 行为不变）：`Start`（回起点）/ `Back`（上一帧）/ `Play|Pause`（**恒 accentDim 主按钮**：`IconButton(…, active = true)`）/ `Back` flipX（下一帧）。当前帧图外画衬底框（`kTitleBg` 底 + 1px `kBorder`，圆角 3，外扩 4px）。信息区 13px 三行：① `anim.play.info_fmt` `kTextDim`；② 保存消息（`kTextOk` / `kTextError`，可折行）→ 否则脏态（`kTextWarn` 圆点 + `anim.status.unsaved`）→ 否则循环状态 `kTextDim`；③ `anim.play.shortcut_hint` `kTextDim`（可用宽 < 240 不画）。
- **D5 事件 chips 行**：行首 `anim.event.row_label` 13px `kTextDim`；chip = 胶囊（圆角 10、高 18）：选中帧 = `kAccent` 底亮字，未注册 = 红 tint α0.45（保持），其余 `kMenuBg` 底 `kText` 字；13px；点击 / 右键 / 流式折行 / 32 截断逻辑不变；`×` 改 `av::ToolIconButton(IconKind::Close, "##evdel", false, !ro)`（宽 20）；`anim.event.add` 钮 13px、`kPopupBg` 底、非 ro 时 1px `kAccent` 描边 + accent 字。
- **D6 帧列表头**：`-##zoomout` / `+##zoomin`（ID 与行为不变）→ `anim.frame.strip_header` 13px `kTextDim` → `anim.frame.strip_shortcuts` 13px `kTextDim`（放不下不画）→ 右对齐 `trFmt(anim.frame.count_fmt, {帧数})` 13px `kTextDim`。
- **D7 空态**：无目标时 `av::EmptyState(tr("anim.empty_title"), <既有提示>)` 替换原单行 `TextDisabled`（`anim.hint_pick_or_new` / `anim.hint_open_target` 的选用逻辑不变）；钩子 `anim.empty`。
- **D8（⑩b，开工时再分解到行）**：段行 / 集名框 / 搜索框 / 计数 / 帧格 / 追加格 / 菜单图标。

## 4. 文案

- 改值 73 键 = [text-parity-anim.md](../../EditorUI/text-parity-anim.md)「改文案」表 `anim.*` 逐键（已写入 worktree）；删除 `anim.set.footnote`；新增（⑩a）`anim.frame.count_fmt` `{0} 帧` / `{0} frames`、`anim.frame.strip_shortcuts` `拖拽重排 · Del 删 · Ctrl+D 复制` / `Drag to reorder · Del to delete · Ctrl+D to duplicate`、`anim.empty_title` `打开动画` / `Open Animation`、`anim.play.shortcut_hint` `Space 播放/暂停 · 拖入图片 = 加帧` / `Space to play/pause · drop images to add frames`。
- 不采用：`anim.big_window` / `anim.dock`（让位）。⑩b 采用：`anim.set.header` / `anim.set.count_fmt` / `anim.frame.append_cell`。
- 对照表重基线（已应用键迁「保留」、退役键入「删除」、新键登记、统计回填）由主会话在集成时做——子智能体不改 docs（批⑤ DevLog 教训 5）。

## 5. 任务分解

| 步 | 任务 | 文件 | 内容 |
|---|---|---|---|
| ⑩a | T1 | `AnimationPanel.cpp`（`:557`、`:1676-1683`） | D1 ① ② |
| ⑩a | T2 | `AnimationPanel.cpp:2889-2897` | D2 横幅 |
| ⑩a | T3 | `AnimationPanel.cpp:2250-2319` | D3 帧操作行 |
| ⑩a | T4 | `AnimationPanel.cpp:2321-2411` | D4 传输 / 衬底 / 信息三行 |
| ⑩a | T5 | `AnimationPanel.cpp:2416-2514` | D5 chips |
| ⑩a | T6 | `AnimationPanel.cpp:2917-2924` | D6 列表头 |
| ⑩a | T7 | `AnimationPanel.cpp:3006-3011` | D7 空态 |
| ⑩a | T8 | — | 验证：构建 · ctest · gate l0 · l1 `--add anim-chain-smoke,anim-chain-smoke-en` · 截帧 zh / en |
| ⑩b | T9–T12 | `AnimationPanel.cpp:460-658`、`:1480-1686`、右键菜单 | D8（另发任务书） |
| — | 落账 | — | DevLog / 05-Editor / M15.md / WIP / AGENTS / text-parity 重基线（主会话） |

## 6. 验收判据

- **行为不变**：`--smoke-anim` zh / en 绿（`animpanel.*` / `sheetpick.*` / `animset.*` / `clipcreate.ok` 钩子、帧格交互件 ID、Play 态只读守卫、en 底行越窗锚）；加帧四通道、保存、复制 / 删除帧、fps / 循环 / 名称、传输、事件增删改全部可用。
- **门禁**：gate l0 9/9；l1 + `--add` 全绿（红先 `--only` 隔离复跑归因）；`Engine/` 零 diff；ctest 4/4（含 imgui-isolation 字面色 lint）；`check_alignment` 全绿（`anim.set.footnote` 零引用）；ImGui ID 冲突 0。
- **截帧**：`/tmp/m15-b10/{anim-zh,anim-en}.png`。

## 7. 风险与让位

- **R1** `anim.json` 与 ⑪ 共用（`animctrl.*` / `anim.lint.*`）：⑪ 排在本批落地之后串行。
- **R2** 帧格是交互件（`GetItemID()` 非零）；⑩a 不动 `DrawFilmstrip`。
- **R3** 帧操作行多一行内混合控件，右区总高 +6–10px（Play 态另加横幅 30px）：冒烟帧锚以钩子矩形为准，不依赖固定像素位。
- **让位**：大窗 / 停靠切换（功能面）；面包屑（与左列重复）；底部紧凑 / 大窗两套布局（D-⑩ 维持现状）；衬底棋盘格；搜索命中高亮。

## 8. 实测与收口（待填）

- 构建 / 门禁 / 截帧 / 残差登记。
