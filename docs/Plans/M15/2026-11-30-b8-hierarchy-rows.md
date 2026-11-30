# M15 批⑧ —— 层级自绘（行渲染层 / 搜索着色 / 组头与层行 / 右键菜单图标）

Status: **📋 侦察完成 · 待开工**（2026-11-30 只读侦察落账；关键链 ⑤ ✅ → ⑥ 🚧 → **⑧ 待 ⑥ 落地**→ ⑨）——依据 [M15.md](./M15.md) §1 ⑧ / §3 · [批⓪ 方案](./2026-11-29-b0-plan-and-schedule.md) §5 ⑧ · [ADR-030](../../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) K1 / D-⑦ / D-⑬ / P9 / P12 · [layout-en-narrow.md](../../EditorUI/layout-en-narrow.md) §2 · [text-parity-inspector.md](../../EditorUI/text-parity-inspector.md) hierarchy 段 · 原型 [`panels.mjs`](../../EditorUI/panels.mjs) `:23-243`。执行方式（待开工时定）：主会话任务书 + `deepseek-implementer`，独立 worktree；**回归面最大，串行独占**（不与 ⑨ 并行）。

## 1. 目标与范围

- **行渲染层自绘**（K1 / D-⑦）：层级行按原型——行距 24、缩进 14 / 级、选中 = `kSelectRow` 圆角底 + 2px 左条（主选中）、悬停底、chevron + 类型图标 + 名称 16px、徽标；**`TreeNodeEx` 的状态与命中语义、`ImGuiListClipper`、拖放、键盘导航、重命名全部保留**，渲染层可单独回退。
- **搜索**：命中段 accent 着色、非命中祖先变暗、结果计数行。
- **组头与层行**：Play 组头 / 瓦片地图组头按原型头框画法（文本与分隔线跟引擎，P9）；层行、眼睛 / 锁、活动徽标、「实体」分隔行对齐原型几何。
- **右键菜单**：23 处 `MenuItem` 接 `ui::MenuItemIcon`（行内图标 + 右对齐快捷键，裁决点 ③；批⑤ P7 的续篇）。
- **空态与提示**：空场景两行空态（可点「创建实体」）；底部快捷键提示（可砍）。
- **不做**（让位，见 §6）：悬停行操作（＋ / ⋯）；编辑态场景根行；改名提示行；拖放指示线样式（原型未画）；折叠内联摘要（归 ⑨）；Shift / 框选、同级排序、Home / End 导航（引擎没有的交互不做）。

## 2. T0 预检（HEAD `fa08f16`；2026-11-30 只读侦察）

| # | 事实 | 证据 |
|---|---|---|
| 1 | **行距 28px**（非原型 24）：`TreeNodeEx` 非框架行盒高 = 字号 22 + `ItemSpacing.y` 6（`kItemGapY`） | `HierarchyPanel.cpp:490-491`；`Theme.h:97`；`Theme.cpp:23` |
| 2 | **缩进 21px / 级**（非原型 14）：`IndentSpacing` 在 `Editor/` 下无赋值，层级靠 `TreePop` 自动缩进 | `HierarchyPanel.cpp:671` |
| 3 | 行 = `TreeNodeEx((void*)(uintptr_t)e.id, flags, "     %s", DisplayName(scene, e))`；flags = `OpenOnArrow \| OpenOnDoubleClick \| SpanAvailWidth`（+ 叶 `Leaf \| NoTreePushOnOpen`、+ 选中 `Selected`、+ 首见 `DefaultOpen`）；选中 / 悬停底全部来自 ImGui `Header / HeaderHovered / HeaderActive`（= `kSelectRow` 系），圆角 0、无左条 | `HierarchyPanel.cpp:476-491`；`Theme.cpp:50-54` |
| 4 | 行内直绘只有两处：类型图标（槽 = 行高 × 0.9、边 = 行高 × 0.85，中心 x ≈ 行左 + 40.7；Prefab 染 accent，其余 text；判定 Prefab > Script > Sprite > 空实体）与 DDOL 徽标；全程主字号 | `HierarchyPanel.cpp:485-528` |
| 5 | **`LastItemData` 链**：选中（`IsItemHovered && IsMouseReleased(Left)`）、拖源、拖靶、右键全部依赖「`TreeNodeEx` 之后未提交新 item」；图标 / 徽标只走 drawlist 故成立；改名 `InputText("##rename")` 插在其间 | `HierarchyPanel.cpp:529-600`、`:535-548` |
| 6 | `TreePop` 配对用提交时的 `hadChildren`（行内拖放会当场改父子） | `HierarchyPanel.cpp:644-673` |
| 7 | `ImGuiListClipper` 两处（编辑态、Play 组内），阈值 = 全叶且根数 > 256；`clip.Begin(count)` 不传行高，靠首行测量 → **行距须在 clipper 内恒定** | `HierarchyPanel.cpp:252-257`、`:414-419` |
| 8 | 层行（M12）不走 `TreeNodeEx`：`Selectable("##layer_row", AllowDoubleClick, (nameW, 0))` 高 24、行距 30；名称 drawlist x = 行左 + 24；眼睛 / 锁 = 行右端两个 `InvisibleButton(iconW × rowH)`（`LayerIcons.h`）；活动徽标；层改名 `InputText` | `HierarchyPanel.cpp:836-978` |
| 9 | 瓦片地图组头 `TreeNodeEx("##tilemap_group", DefaultOpen \| SpanAvailWidth, "  %s")` + 组右键 + 行尾 `+`；层行分段 = 线上行 → `DrawLayerSeparator`（`##layer_sep`，高 = 行高 + 6，上半 = 实体之上）→ 线下行；组底空白拖靶 `##layer_end` | `HierarchyPanel.cpp:980-1058`、`:801-834` |
| 10 | Play 态：`DrawPlaySceneGroups` 三组（DDOL → 已装载场景 → 未指派）；组头 = `TextUnformatted(label)` + `Separator()`；无场景根行、无空态提示、无拖放指示线 | `HierarchyPanel.cpp:334-437`、`:403-412` |
| 11 | 右键菜单 5 个弹层共 **23 处裸 `MenuItem`**、零图标；快捷键全嵌在文案键里（括注） | `:169-182`、`:274-289`、`:606-632`、`:906-925`、`:994-1013` |
| 12 | 钩子 4 处：`"hier." + tag`（`TreeNodeEx` 行矩形，hovered 实参 = `IsItemHovered()`，受 `meta->tag[0]` 守卫）、`hier.layer_sep`、`"hier.layer." + id`、`hier.tilemap_group`；测试口 7 个（`CreateLayerForTest` … `TilemapGroupVisibleForTest`） | `HierarchyPanel.cpp:493-495`、`:811`、`:864-865`、`:993`；`BuiltInPanels.h:60-67` |
| 13 | 冒烟依赖：smoke-ui f75–108（`hoverOk("hier.Gate")` 读 hovered 实参；拖放按下点 = Gate 中心 **x + 24**；重命名链 F2 后 2 帧内 `InputText` 出现）；smoke-tile f112–115（Decor 行中心按下 → `mn.y − 8` → `hier.layer_sep` 上 25% 高释放）、f96 / f153（组可见性） | `EditorAppSmoke.cpp:1222-1305`；`EditorAppSmokeTile.cpp:394-454`、`:547-549` |
| 14 | ImGui 自绘的行内元素：箭头 x = 行左 + `FramePadding.x`、缩放 0.7；文字 x = 行左 + `FontSize + 2 × FramePadding.x`；叶子画圆点、文字不左移 | `imgui_widgets.cpp:7164-7175`（1.92.9b） |
| 15 | 原型几何：行高 24；缩进 `12 + 级 × 14`；chevron 16px @ 缩进、y + 4；类型图标 16px @ 缩进 + 18；名称 16px @ 缩进 + 40；选中 `(4, y, w − 8, 24)` `selRow` 圆角 3 + 主选中 `(4, y, 2, 24)` accent；悬停 `bgHover`；徽标 h 16 圆角 8 accentDim；层行名称 x 24、眼睛 @ `w − 52`、锁 @ `w − 28`；分隔行 13px textDim + 线 border α0.6 | `panels.mjs:55-119` |
| 16 | 原型 ENT 类型表：group `box` textDim · prefab accent · sprite accent · light `sun` warn · camera textDim · ui 紫 · tile 青 · script ok · audio 青 | `panels.mjs:10-20` |
| 17 | 图标缺口：`sun`（Light2D 行）、`detach`（右键「脱离父级」）在 ICONS 有、`IconKind` 无——开工前由主会话预置；`more`（悬停 ⋯）随让位不补 | [icon-map.md](../../EditorUI/icon-map.md) |
| 18 | 文案：改 12 键（6 键拆快捷键 + 创建三项 + `hier.group_ddol` + `hier.detach` + `hier.make_prefab`）；新增 10 键（搜索计数 ×2、空态 ×4、快捷键提示、改名提示、跨场徽标、已装载后缀） | [text-parity-inspector.md](../../EditorUI/text-parity-inspector.md) `:83-117` |

## 3. 设计决定（开工时再分解到行；以下为侦察后定稿口径）

- **D1 行距与缩进**：树子窗口（`"tree"`）内 `PushStyleVar(ItemSpacing.y, 2)`（行距 28 → 24）与 `PushStyleVar(IndentSpacing, 14)`（21 → 14；ADR-030 P12 以 EditorUI 为准）。clipper 内行距恒定 ✓。
- **D2 渲染层分离**（自绘只在渲染层，可单独回退）：`TreeNodeEx` 原样保留（ID / flags / 开合状态 / `LastItemData` 链 / `TreePop` 配对不动，label 不变）。调用之后、任何其它 item 之前，先按行盒上下各外扩 1px 画整行底（选中 `kSelectRow` 圆角 3 + 主选中 2px `kAccent` 左条；未选中且 `IsItemHovered()` → `kBgHover`；否则 `kBgDeep`——**盖住 ImGui 自绘的箭头 / 叶圆点 / 标签**），再在其上自绘：chevron（有子 = `ChevronRight` / `ChevronDown` 16px，x = 行左 + 12；叶子留空）、类型图标 16px（x = 行左 + 30）、名称 16px（x = 行左 + 52，`av::DrawTextEllipsified`；选中 `kTextBright` / 搜索态非命中祖先 `kTextDim` / 否则 `kText`）、DDOL 徽标（右缘，沿用）。行盒 = `GetItemRectMin/Max`（22 高），外扩后 24。
- **D3 类型图标**：判定顺序沿用 Prefab > Script > Sprite > 空实体，前插 Light2D → `IconKind::Sun`（`kTextWarn`）。**核实结论（2026-11-30）**：`ecs::Light2D` 存在（`Engine/Components/LightComponents.h:27`，`Engine/Components/` 目录下）；`Camera2D` 只是渲染器结构（`Engine/Renderer/Camera2D.h:11`）不是实体组件——**不加摄像机行图标**。Prefab / Sprite 染 `kAccent`，其余 `kText`；搜索态非命中祖先图标 α0.5。
- **D4 搜索态**：命中段（首个 ASCII 不区分大小写命中，`StrIStr` 同口径）染 `kAccent`，其余字符 `kTextBright`；非命中祖先整行变暗；树顶计数行（13px `kTextDim`，高 26）：左 `hier.search_result_fmt`、右 `hier.search_clear_hint`；Esc 清空搜索词（焦点在搜索框时）。
- **D5 组头与分隔行**：Play 组头 / 瓦片地图组头 = 圆角 3 头框（底 `kTableHead`）+ 16px 文字；**文本与分隔线语义跟引擎**（P9：活动场 accent、`Separator` 保留）；「实体」分隔行按原型（13px `kTextDim` 文字 @ x 12 + `kBorder` α0.6 细线），`##layer_sep` 矩形与「上半 = 实体之上」判定不变。
- **D6 层行**：名称 x = 行左 + 24（16px，超宽省略号）；活动徽标（`kAccent` α0.22、圆角 3、字 accent）；眼睛 16px @ 右缘 − 52、锁 16px @ 右缘 − 28（`InvisibleButton` 命中区保持 `iconW × 行高`）；选中 `kSelectRow` + 2px 左条、悬停 `kBgHover`；行距 24；停用层名称 α0.55（现状）。
- **D7 右键菜单**：23 处 `MenuItem` → `ui::MenuItemIcon(app, IconKind, label, shortcut, …)`；快捷键由第二实参右对齐：`hier.rename_f2` / `hier.duplicate_ctrl_d` / `hier.delete_del` / `hier.detach`（`hier.*` 6 键之列含层行三键：`layer_rename_f2` / `layer_duplicate_ctrl_d` / `layer_delete_del`）；图标：创建 `Add` / 精灵 `Sprite` / UI 文档 `AssetRml`、重命名 `Rename`、复制 `Duplicate`、删除 `Delete`、脱离父级 `IconKind::Detach`（预置）、创建 Prefab `AssetPrefab`、层菜单同形 + 上移 / 下移 `UpDir` / 镜像、全部显示 `Eye`、全部解锁 `LockOpen`。
- **D8 空态**：编辑态空场景 → `av::EmptyState(hier.empty_title, hier.empty_hint, hier.empty_action)`，动作 = 打开既有 `create_entity` 弹层（不新增创建路径）。
- **D9 底部快捷键提示**（可砍）：`"tree"` 子窗口底缘 drawlist 13px `kTextDim` = `hier.shortcut_hints`。
- **D10 文案**：改 12 键 + 新增（采用：`hier.search_result_fmt` / `search_clear_hint` / `empty_title` / `empty_hint` / `empty_action` / `shortcut_hints`；**不采用**：`empty_hint2`、`rename_hint`、`cross_scene_badge`、`scene_loaded_suffix`——引擎无对应呈现）。

## 4. 文案（zh-CN / en 同批；键面 = [text-parity-inspector.md](../../EditorUI/text-parity-inspector.md) hierarchy 段）

- 改 12：`hier.create_empty` 空实体 / Empty Entity · `hier.create_sprite` 精灵 / Sprite Entity · `hier.create_ui_doc` UI 文档 / UI Document · `hier.rename_f2` 重命名 / Rename · `hier.duplicate_ctrl_d` 复制 / Duplicate · `hier.delete_del` 删除 / Delete · `hier.detach` 脱离父级 / Detach From Parent · `hier.make_prefab` 创建 Prefab / Create Prefab · `hier.group_ddol` DontDestroyOnLoad（跨场景保留）/ DontDestroyOnLoad (persists across scenes) · `hier.layer_rename_f2` 重命名 / Rename · `hier.layer_duplicate_ctrl_d` 复制 / Duplicate · `hier.layer_delete_del` 删除 / Delete。
- 新增（采用 6）：`hier.search_result_fmt` `{0} 个匹配` / `{0} matches` · `hier.search_clear_hint` `Esc 清除` / `Esc to clear` · `hier.empty_title` `场景为空` / `Scene is Empty` · `hier.empty_hint` `创建第一个实体，或把 Prefab 拖进场景` / `Create the first entity, or drag a Prefab into the scene` · `hier.empty_action` `创建实体` / `Create Entity` · `hier.shortcut_hints` `F2 重命名 · Del 删除 · Ctrl+D 复制` / `F2 rename · Del delete · Ctrl+D duplicate`。
- 注意：`hier.layer_*` 四个 tooltip 键被 `InspectorPanel.cpp:2244,2290,2292` 与 `TilePalettePanel.cpp:681,694` 复用，改值须同步核对。
- 对照表重基线由主会话在集成时做（子智能体不改 docs）。

## 5. 任务分解（开工时定稿）

| 任务 | 文件 | 内容 |
|---|---|---|
| 预置（主会话） | `IconKind.h` / `IconCatalog.cpp` / `EditorTests.cpp` / `icon-map.md` | `IconKind::Sun` / `Detach`（ICONS 已有路径） |
| T1 | `Editor/Strings/{zh-CN,en}/hierarchy.json` | §4 |
| T2 | `HierarchyPanel.cpp:163-185`、`:235-268` | D1 行距 / 缩进；D4 搜索计数行与 Esc |
| T3 | `HierarchyPanel.cpp:467-642`（`DrawNodeRow`） | D2 行渲染层；D3 类型图标；D4 命中着色 |
| T4 | `HierarchyPanel.cpp:334-437`、`:801-834`、`:980-1058` | D5 组头 / 分隔行 |
| T5 | `HierarchyPanel.cpp:836-978`（`DrawLayerRow`） | D6 层行 |
| T6 | 五个弹层 23 处 | D7 菜单图标与快捷键 |
| T7 | `OnGui` 树主体空分支 | D8 空态；D9 底部提示 |
| T8 | — | 验证：构建 · ctest · gate l0 · l1 `--add smoke-ui,smoke-tile,smoke-tilemap,smoke-ysort,smoke-light,final-acceptance` · 万级行 OnGui 预算 · 截帧 zh / en |
| T9 | — | 落账（主会话）：DevLog / 05-Editor §2 / M15.md / WIP / AGENTS / text-parity 重基线 |

## 6. 风险与让位

- **R1 `LastItemData` 链**：D2 的全部绘制必须只走 drawlist，不得在 `TreeNodeEx` 与既有选中 / 拖放 / 右键代码之间提交任何 item（含 `Dummy` / `SetCursorPos`）。
- **R2 冒烟钉板**：`"hier." + tag` 钩子矩形与 hovered 实参必须继续来自 `TreeNodeEx` 的 `GetItemRect*` / `IsItemHovered()`；smoke-tile 的 `mn.y − 8`（Decor 行上 8px）要求层行上方留白 ≤ 8px；`hier.layer_sep` 整段登记与上半 / 下半判定不变。
- **R3 万级行预算**：行距改 24 后 `final-acceptance` 的万级行 OnGui 不回退；自绘只画可见行（drawlist 离屏早退）。
- **让位顺序**：底部快捷键提示 → 空态动作链接 → Light / Camera 类型图标 → 搜索命中着色；**不砍**：行渲染层本体（选中 / 悬停 / chevron / 图标 / 名称 / 行距 24 / 缩进 14）、菜单图标与快捷键拆分。
- **回退**：D2 / D5 / D6 的绘制若观感不过，可只回退渲染层（恢复 ImGui `Header` 配色与 `ItemSpacing.y = 6` / `IndentSpacing = 21`），交互修复与文案不动。

## 7. 验收判据（机器面）

- 行距 24、缩进 14 / 级；选中行圆角底 + 主选中左条；悬停底；chevron / 图标 / 名称位置如 D2；ImGui 自绘箭头 / 叶圆点 / 标签不可见。
- 行为不变：smoke-ui 重命名链（f75–108）与拖放链、smoke-tile 层拖序跨分隔线（f112–117）、Play 态只读、F2 / Del / Ctrl+D 全部绿；`ImGuiListClipper` 两处生效（万级夹具 OnGui 不回退）。
- 门禁：gate l0 9/9；l1 + `--add` 全绿；`Engine/` 零 diff；ctest 4/4；`check_alignment` 全绿；ImGui ID 冲突 0。

## 8. 实测与收口（待填）
