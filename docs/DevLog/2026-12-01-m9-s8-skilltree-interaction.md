# 2026-12-01 — M9 段后支持批 S8：技能树交互（data-event → C# 技能数据）

**事件**：批① S7 静态原型目检通过后用户开工令「②批② 交互」（2026-12-01）。先出功能流程方案（[批文件](../Plans/M9/2026-12-01-s8-skilltree-interaction.md)），再落 `demo/rmuitest` 内的 C# 数据 / 点击购买 / 状态回推；同日用户反馈「鼠标样式、点击手感不行」→ 追加手感修订（小片引擎/编辑器 Hover + cursor 面）。

**设计定稿（用户口述 → 规则）**：

- 初始仅 `n-hub` 可见（灰、已选中）；点击激活（成本 0）→ 4 邻居显现灰态 + 连线 dim。
- ~~点击灰节点：首击选中 + 出详情卡，第二击购买~~ → **2026-12-01 用户手感反馈后修订**：悬停出卡（引擎 Hover）、**单击购买**、金环跟随 hover、hand 光标、`:active` 按压缩放；中枢仍单击激活。（初版两步方案已废弃，批文件 §4 保留历史。）
- 四态单 class：`state-hidden / state-inactive / state-active / state-maxed` + `selected / affordable`；连线 `state-hidden / state-dim / state-active`。
- 显现 = 无向图相邻 BFS（OR 前置，环安全）；激活 = revealed ∧ rank<max ∧ gold≥cost。
- 效果双类：数值（`SkillTreeStats` 累计，卡片「当前 > 下一级」）与事件（`unlock.*` → `SkillTreeEvents.Triggered` + Toast + 日志）。
- 存档 = `Save.Chan.Meta`（`skilltree.v / gold / rank.<id>`）；读档后 diff 回推 UI。

**交付**：

- `SkillTreeGraph.g.cs`（生成：38 节点 / 50 边）、`SkillTreeCatalog.cs`（38 `SkillDef` + 18 数值表 + `Validate`）、`SkillTreeController.cs`（状态机 / 点击 / 卡片 / 金币 / Toast / 存档 / 自测）。
- `tools/gen-skilltree-layout.py`：NODES/EDGES 单源 → RML（节点/边 id、四态初始 class、子环/光标、卡片/货币/Toast id）+ C# 图常量；RML 头注「生成，勿手改」。
- `skilltree.rcss`：四态 / 连线三态 / 子环光标 / 卡片两行 / Toast；沿用 S7 后端规避（无渐变/阴影，border 简写只吃 width+color，border-radius 用 dp，transition 用秒 + quadratic-out）。
- `GameMain.cs` +1 行显式注册 `SkillTreeController`；`SkilltreePreview.scene` 挂脚本（class 名，guid 0）。

**机器面验证**（2026-12-01）：

- 编译：`rmuitest.dll` 重建成功；脚本注册类型 8 个；启动 `[skilltree] validate OK（38 节点 / 50 连线）`；无 RmlUi parse/texture 警告。
- 自测 `LEMON_SKILLTREE_AUTOTEST=1` → **PASS**（修订后单击版）：hub 免费激活 + 邻居显现 / n-ammo3 单击购买（扣 70）/ n-bolkey 事件 + 扣 160 / rank2·3 + `state-maxed` + 满级连点零扣 / 金 0 购买阻断 + Toast。
- 存档往返：临时自测存档 → `[skilltree] load gold=9629 active=3`，三节点 + 显现 + 金币 + 卡片「已启动」正确回灌；测试后删 `meta.sav`（回 199 开局）。
- 初始态截帧：仅中枢（灰）+ 金环/光标 + 卡片「指挥中枢 / 未激活 > 激活 / 0 / 0/1 / 点击激活」+ 199 金；与用户描述的入场一致。

**真人点击主链（2026-12-01 编辑器 Play 实测）**：

- hub 免费激活（gold 199）→ n-ammo3 购买（70 → 129）→ n-plant3 事件节点（90 → 39，`[skill-event] unlock.plant.vine`）。
- 退/进 Play 后 `[skilltree] load gold=39 active=3`（hub / n-ammo3 / n-plant3）——选中→购买、事件、Meta 存档回灌全通。
- 当时本机存档 = 金币 39 / 3 激活；重置 = 删 `demo/rmuitest/.lemon/saves/meta.sav`。

**手感修订（2026-12-01 用户反馈：鼠标样式 / 点击手感不行）**：

- **引擎**：`UiSubsystem` 每帧 `Context::GetHoverElement()` diff → `UiEventKind::Hover`（enter/leave，payload 区分；不挂 mouseover/out，父子切换不重复）；`SystemInterface::SetMouseCursor` 存 cursor 名 + `MouseCursorName()`。
- **编辑器**：`ApplyGameUiCursor` 在 UI Update 后把 `pointer/text` 映射 `ImGui::SetMouseCursor`（仅 GameView hover 时）；**运行时**：`GameEntry` 映射 SDL 系统光标（pointer/text/default，对象缓存）。
- **C#**：单击购买 + 悬停出卡（`_hovered` / `FocusId` / `RefreshFocus`，金环与卡片跟随 hover，离开回落选中）；事件派发段直接处理，不再排一帧；删除 `_armed` 两步确认。
- **CSS**：`.node { cursor:pointer }`、`.node .icon { cursor:pointer }`、`.node:active`（金边 + `scale(0.96)`，RmlUi 原生按压零延迟）。
- **验证**：临时 `LEMON_UI_HOVER_PROBE=1` 画布坐标钉 `n-hub` → `[ui-cursor] pointer` + `[skill-hover] enter n-hub`；移出 → `[skill-hover] leave n-hub`。探针未入库（demo 专用坐标）。修订后单击自测 **PASS**；C++ 全量增量编译零错。

**偏差 / 发现**：

1. **脚本注册是显式的**：`Behaviours.Register<T>()` 在 `GameMain.Configure`；只加 .cs 文件时宿主报 `脚本类型未注册（跳过）`——已补注册。
2. **`lemon-game` 期望 `Game.dll`**，而 rmuitest 工程的程序集名是 `rmuitest.dll`；本机运行 `lemon-game` 验证时临时 copy 为 `Game.dll`（未入库）。编辑器 Play 不受影响（用 `rmuitest.dll`）。
3. **RmlUi 后端旧坑**复核：无 `CompileShader`（渐变/滤镜不可用）、`box-shadow` 白块、`border` 简写只吃 `<width> <color>`、`border-radius` 用 dp、`transition` 吃秒 + `quadratic-out`；本批全部规避。
4. **两步购买已被用户手感反馈推翻**：初版因无 Hover 采用两步；同日补通用 Hover + cursor 后改单击购买。引擎 `Hover` 事件与 cursor 名是通用能力（不绑技能树），后续 UI 可直接用。
5. **Hover 光标名在一帧内会出现 pointer/空交替**（`SetPointer` 的 move 与 `Context::Update` 各回调一次）；宿主在 Update 后取最后一次 = pointer，编辑器/SDL 映射稳定，不闪。
6. **`imgui-isolation` 是文本扫描**：手感片初版在 `Engine/Ui/UiSubsystem.cpp` 注释里写了宿主光标名（含 ImGui 字样）→ l0 红；改成「编辑器宿主」后 `l0` **10/10 PASS**。教训：引擎侧连注释也别出现 ImGui。
7. **并行提交混入**：M13-b1 代码提交 `b2db3a5` 把本批引擎手感片（`Engine/Ui/*` Hover/cursor + `GameEntry` SDL 光标）一并携入；S8 自身代码提交只剩 `Editor/App` 光标映射 + demo/rmuitest。后续避免与其它批同时改同一文件。

**敞口**：真人手感复验（悬停卡片/手型/按压/单击购买/事件 Toast/金币不足/满级）= 用户窗口；数值接战斗、平移/缩放、视觉细项 = S8b / 后续。
