# M9 段后支持批 S8 —— 游戏 UI 技能树交互（data-event → C# 技能数据 / 点击解锁 / 状态回推）

Status: done ✅ 2026-12-01（逻辑 / UI 状态机 / 存档 / 自测全绿；真人点击主链 2026-12-01 实测通过；**同日手感修订**：悬停出卡 + 单击购买 + 手型光标 + 按压反馈）——批① 静态原型 = [S7](./2026-12-01-s7-game-ui-skilltree.md)（done ✅，资产入库）。本批 = `demo/rmuitest` 的 RML/CSS + C# 脚本 + **一小片引擎/编辑器手感面**（UiSubsystem Hover/cursor、EditorApp ImGui 光标、GameEntry SDL 光标）。

> 用户口述目标（2026-12-01）：开局只显示中间初始技能（灰色）→ 点击激活 → 与它相连的技能图标出现（灰色）→ 继续点击激活；激活后部分技能修改数值、部分触发事件。要求先给功能流程方案，再接 C# 数据 / 点击购买解锁 / 状态回推。

## 1. 目标与非目标

**做**：
- 38 节点 / 50 连线的技能图数据（id / 前置连线 / 费用 / 等级上限 / 效果）。
- 迷雾式显现：初始仅 `n-hub`；激活节点后其相邻节点显现为灰色（不可用的仍灰）。
- 悬停出卡（引擎通用 Hover 事件）→ 单击购买；中枢开局已选中，单击免费激活。
- 金币扣费、等级 1..N、满级锁定、金币不足阻断。
- 两类效果：数值加成（卡片显示「当前 > 下一级」）与事件触发（解锁武器/伙伴，Toast + 日志）。
- 状态回推：节点状态 class / 连线状态 / 详情卡 / 金币 / Toast；存档（`Save.Chan.Meta`）。
- 启动自检（图 id/边/catalog 一致）+ 确定性自测序列（环境变量门控）。

**不做（本批）**：
- 悬停详情卡（引擎 `UiEventKind::Hover` 仍留位；需要 C++ 小批 → 后续）。
- 拖拽平移 / 缩放 / 重排 / 洗点。
- 数值真正驱动战斗（rmuitest 无战斗；数值模型 + 卡片显示 + 日志即交付）。
- 数据表 `.tab` 化 / 运行时生成布局（当前 RML 仍为设计期布局；布局脚本生成 id/边与 C# 图常量）。
- 本地化（文案 zh 硬编码；后续 `{{tr:}}`）。

## 2. 数据模型（C#）

`SkillTreeCatalog.cs`：

```csharp
public enum SkillEffectKind { Stat, Event }

public sealed class SkillDef {
    public string Id;          // 与 RML 节点 id 一致（n-hub / n-ammo ...）
    public string Name;        // 节点名（日志 / Toast）
    public string CardTitle;   // 详情卡标题（数值名 / 事件名）
    public int Cost;           // 每级金币；中枢 = 0
    public int MaxRank;        // 1..3
    public SkillEffectKind Kind;
    public string Payload;     // Stat = 数值键 / Event = 事件名
    public float PerRank;      // Stat 每级增量；Event 忽略
    public bool Starter;       // 仅 n-hub
}
```

- **图常量**：`SkillTreeGraph.g.cs`（由 `tools/gen-skilltree-layout.py` 生成）提供 `NodeIds[]` + `Edges[]`；RML 由同一脚本生成，**id / 边不手抄**。
- **自检**：`Validate()` 检查节点 id 唯一、每条边端点有定义、Starter 恰 1 个、MaxRank ≥1、Event 节点 MaxRank = 1、每条边 id 可由 `e-<A>-<B>` 互推。
- **数值表**（`StatSheet`，基础值 + 加成）：
  - 百分比：`missile_damage` / `fire_damage` / `lightning_damage` / `crit_chance` / `crit_damage` / `attack_speed` / `area` / `move_speed` / `pickup_bonus`。
  - 平值：`max_hp` / `regen` / `armor` / `projectiles` / `missile_count` / `chain` / `revives`。
  - 时长：`burn_duration`。
  - 基础值（显示口径）：暴击 5% / 暴伤 150% / 弹丸 1 / 导弹 1 / 移速 100% / 生命 100；其余 0。
  - 卡片数值 = **全树累计**（不是单节点增量），例如两个导弹节点后「0% > 10%」的 0% 已含其他来源。
- **事件名**：`unlock.weapon.cannon` / `unlock.missile.homing` / `unlock.fire.nova` / `unlock.fire.burst` / `unlock.lightning.storm` / `unlock.lightning.strike` / `unlock.plant.vine` / `unlock.companion.skull` / `unlock.revive` / `skill.tree.online`。C# 暴露 `SkillTreeEvents.Triggered(name, nodeId)` 静态事件；本 demo 自己订阅并 Toast + 日志。

## 3. 状态机

节点四态（单 class，避免多 bool 爆炸）：

| 状态 | class | 规则 |
|---|---|---|
| 隐藏 | `state-hidden` | 未显现；`display:none`；不可点 |
| 未激活 | `state-inactive` | 已显现、rank=0；灰边/灰图标；可选中 |
| 激活 | `state-active` | rank≥1 且未满级；学校色边框（3dp） |
| 满级 | `state-maxed` | maxRank>1 且 rank=maxRank；金边 |

附加 class：`selected`（金环 + 箭头光标，全树唯一）、`affordable`（未激活且金币够，边框略亮）。

**显现规则**（无向图 BFS / OR 前置）：
- 初始 `revealed = {n-hub}`；`ranks` 全 0。
- 节点激活 → 其所有相邻节点加入 `revealed`（一旦显现永不回退）。
- 由此「激活 → 邻居出现」就是用户要的流程；多亲节点/环用 OR 自然成立（不引入 AND 前置）。
- 激活前置 = `revealed && rank < maxRank && gold >= cost`；`revealed` 已隐含至少一个激活邻居（中枢例外：开局即 revealed）。

**连线三态**：`state-hidden` / `state-dim`（可见但不通，一端激活）/ `state-active`（两端都激活，学校色）。
`visible = (aActive && bRevealed) || (bActive && aRevealed)`；`active = aActive && bActive`。

## 4. 交互流程（2026-12-01 手感修订：悬停出卡 + 单击购买）

> 用户 2026-12-01 反馈：「鼠标样式、点击手感不行」→ 废弃初版两步确认，改为标准
> hover 预览 + 单击购买；为此补了通用引擎 `Hover` 事件与 cursor 名映射（见 §6a）。

1. **悬停**任意已显现节点 → 金环/光标跟随 hover，详情卡立即显示该节点的
   名称/效果/费用/等级/状态；RmlUi `cursor:pointer` → 编辑器手型 / 运行时 SDL 指针手。
2. **单击**已显现节点 → 立即购买一级（金币够 ∧ 未满级）；扣费、刷新数值/事件、
   显现它的邻居。选中态落在此节点（hover 离开后金环回到选中节点）。
3. 金币不足：单击只选中 + 卡片「金币不足」（红字）+ Toast，不扣费。
4. 满级：卡片「已满级」/「已解锁」/「已启动」，单击不扣费。
5. 中枢 `n-hub` 开局已选中；悬停出卡，单击免费激活 → 4 邻居灰态显现。
6. 按压反馈：`:active` 立即变亮边 + `scale(0.96)`（RmlUi 原生，不等事件）；
   悬停/按压类 CSS 不经过 C#，手感零延迟。

**详情卡字段**：
- 标题：`CardTitle`（数值名 / 事件名）。
- 值行：`当前 > 下一级`（数值）；事件 = `未解锁 > 解锁`；满级 = `已满级`（隐藏箭头与 next）；已解锁事件 = `已解锁`。
- 左格：金币图标 + 费用（0 也显示 0；不足变红）。
- 右格两行：`rank / maxRank` + 状态词（`点击购买` / `点击升级` / `金币不足` / `已满级`）。
- Toast：事件触发/金币不足时顶部中间短提示（1.5s）。

> **历史方案（已废弃，保留记录）**：初版因引擎不派发 Hover，采用「首击选中出卡、
> 再击购买」。用户实测认为鼠标样式与点击手感不行 → 补通用 Hover 事件（C++ 小片）
> 后回到单击购买；中枢仍是一点即激活。

## 5. UI 契约（RML/RCSS）

- 节点：`id="n-*"` + `class="node n-* [hub|key|round|oct] state-* [selected] [affordable]"` + `data-event="skill-pick"` + 子元素 `<span class="ring"/><span class="ring ring2"/><img class="icon"/><img class="cursor"/>`。
- 连线：`id="e-<A>-<B>"` + `class="edge e-* state-*"`。
- 卡片：`d-title` / `v-cur` / `v-arrow` / `v-next` / `d-cost` / `d-rank` / `d-state` / `d-cost-cell` / `d-count`。
- 货币：`gold-num` / `gem-num` / `star-num`。
- Toast：`toast` / `toast-text`。
- 初始静态态必须 = 无存档开局（中枢可见选中、其余隐藏、连线隐藏、卡片中枢、金币 199），避免 C# Start 前闪一帧。
- RCSS 新增：`.state-hidden{display:none}`、`.state-inactive` 灰边/灰图标、`.state-active` 3dp、`.state-maxed` 金边、`.selected .ring/.cursor` 显示、`.affordable` 亮灰边、`.edge.state-dim` 灰线、`.d-count` 两行、`.toast.show`；**手感面** = `.node { cursor:pointer }`、`.node .icon { cursor:pointer }`、`.node:active`（金边 + `scale(0.96)`）。
- Hover 事件：引擎每帧 `Context::GetHoverElement` diff；`Kind=Hover`、`key=节点 id`、`ev="skill-pick"`、`payload="enter"/"leave"`；光标名走 `SystemInterface::SetMouseCursor` → `UiSubsystem::MouseCursorName`。
- 已知后端限制（S7 实测）：无 `CompileShader` → 不用渐变/滤镜；`box-shadow` 白块；`border` 简写只吃 `<width> <color>`；`border-radius` 用 dp；`transition` 用秒 + `quadratic-out`。本批沿用纯色/边框。

## 6. C# 控制器流程

`SkillTreeController : LemonBehaviour`（挂 `SkilltreePreview.scene` 的 `UI_Skilltree` 实体）：
- `Start`：`UI.Show(Doc)` → 订阅 `UI.Events` → `LoadState()`（Meta 档）→ 建 `_last` 缓存（按 RML 初始态播种）→ `RefreshAll()`（只推差异）→ `UI.Apply()`。
- `OnUi`（事件派发段直接处理，少一帧排队）：`Click + ev=skill-pick` → `HandleClick`（选中 + 立即购买/阻断）；`Hover + ev=skill-pick` → `_hovered=key`（enter）/ 清空（leave）→ `RefreshFocus`（金环 + 卡片，不动四态/金币）。
- `Update`：Toast 计时；自测序列。
- 每次状态变化：**diff 推送**（节点状态 class、selected/affordable、连线三态、卡片、金币）→ `UI.Apply()`；单次点击量级 < 40 ops，远低于 256 op/帧。
- 存档：`Save.SetString("skilltree.v","1", Meta)` + `skilltree.gold` + 逐节点 `skilltree.rank.<id>`；激活后 `Save.Flush()`。
- 读档：未知 id / rank 越界 / 版本不符 → 忽略并回落默认；读档后 `RefreshAll()` 一次推差异（必要时分帧）。
- 数值重算：`StatSheet.Total(key)` = base + Σ(rank × perRank)；事件解锁集合独立。
- 日志：`[skill] 激活 <id> rank=r cost=c gold=g`；事件 `[skill-event] <name> (<id>)`；自测 `[skill-autotest] ... PASS/FAIL`。悬停不逐次打日志（临时探针期用过 `[skill-hover]`，正式版移除防 Console 刷屏）。

## 7. 边界与细节

1. **环/多亲**：OR 显现；环不会死锁；已显现不回退。
2. **隐藏节点点击/悬停**：`display:none` + C# 二次守卫（不可能命中）。
3. **重复点击/连点**：事件派发段直接处理；每击扣费；满级后 no-op；`UI.Apply` 同值去重。
4. **文档装载时序**：`Start` 先 `UI.Show(Doc)`（通道 B 兜底），再推 ops；与 UIDocument 声明装载幂等。
5. **op 预算**：点击/悬停只推差异（<40 ops）；读档全量 diff 实测 <256（38 节点 + 50 边最大差异），本批未分帧。
6. **存档兼容**：版本键 + 未知 id 忽略；删节点不会崩；金币夹取 ≥0。
7. **自测隔离**：`LEMON_SKILLTREE_AUTOTEST=1` 时忽略存档、金 9999、按固定序列调用同一 `HandleClick`，最终 `PASS/FAIL`；正常路径零影响。
8. **UI/数值解耦**：`StatSheet`/事件是纯 C# 模型；未来战斗系统订阅 `SkillTreeEvents` 或读 `SkillTreeController.Stats` 即可。
9. **Hover 边沿**：引擎 `GetHoverElement` 每帧 diff；icon/ring 父子切换不重复 enter/leave；指针移出画布（`SetPointer(false)`）→ leave。
10. **Cursor 名**：RmlUi `cursor` 属性 → `SetMouseCursor` 存名；编辑器只在 `gvCanvasHovered_` 时映射 ImGui 手型，运行时映射 SDL；空名 = 默认箭头。

## 8. 验证计划

| # | 判据 | 方式 |
|---|---|---|
| 1 | C# 编译零错误 | 编辑器打开 `demo/rmuitest`（重建 `rmuitest.dll`） |
| 2 | 初始态 = 仅中枢 + 199 金 + 卡片中枢 | Play `SkilltreePreview.scene` 截帧 / 日志 |
| 3 | 中枢点击 → 4 邻居显现灰 + 连线 dim | 自测序列 + 截帧 |
| 4 | 邻居单击购买 → 扣费 + 激活色 + 再显现 | 自测序列（断言 ranks/gold/revealed） |
| 5 | 事件节点触发 → Toast + 日志 + `SkillTreeEvents` | 自测序列（n-bolkey / n-cannon） |
| 6 | 金币不足 / 满级 / 连点 | 自测序列断言 gold 不变 / rank 不变 |
| 7 | 存档往返 | 自测第二次启动读档断言；或手动 Stop→Play |
| 8 | RML/C# id/边一致 | 生成器输出 + `Validate()` + 启动自检日志 |
| 9 | Hover enter/leave + cursor 名 | 临时 `LEMON_UI_HOVER_PROBE` 画布坐标钉点：`[skill-hover] enter/leave n-hub` + `[ui-cursor] pointer` |
| 10 | 引擎/编辑器手感片 | `git diff` 见 §9；编译零错 |

## 9. 文件清单

- 新增：`demo/rmuitest/Assets/Scripts/SkillTreeGraph.g.cs`（生成）、`SkillTreeCatalog.cs`、`SkillTreeController.cs`；`demo/rmuitest/tools/gen-skilltree-layout.py`（RML + 图常量生成）。
- 修改（demo）：`demo/rmuitest/Assets/UI/skilltree.rml`（生成：状态 class / 子环光标 / 边 id / 卡片与货币 id / Toast）、`skilltree.rcss`（状态 class / 子环光标 / 卡片两行 / Toast / `:active` / cursor）、`demo/rmuitest/Scenes/SkilltreePreview.scene`（挂 `SkillTreeController`）、`GameMain.cs`（注册）。
- 修改（手感片）：`Engine/Ui/UiSubsystem.{h,cpp}`（Hover 边沿 + cursor 名）、`Editor/App/EditorApp.{h,cpp}` + `EditorAppUiBridge.cpp`（ImGui 手型映射）、`Engine/Entry/GameEntry.cpp`（SDL 光标）。
- 文档：本批文件 + `M9.md` 一行 + 收口 DevLog + `docs/Agents/user-windows.md`（视觉走查项）。

## 10. 批拆分

- **S8a（本批核心）**：数据/状态机/点击/扣费/显现/事件/卡片/金币/存档/自测。
- **S8b（视觉与体验，后续）**：选中环脉冲节奏/Toast 淡入、满级徽章、平移/缩放、数值接战斗；悬停详情与手型光标已在本批手感修订落地。

## 11. 实现与验证（2026-12-01 收口）

**实际交付**（在 §9 清单上补齐）：

| 文件 | 内容 |
|---|---|
| `demo/rmuitest/Assets/Scripts/SkillTreeGraph.g.cs` | 生成：38 `NodeIds` + 50 `Edges`（布局生成器同源） |
| `demo/rmuitest/Assets/Scripts/SkillTreeCatalog.cs` | 38 `SkillDef`（费用/等级/数值键/事件名）+ 18 项数值表 + 图/定义 `Validate()` + `SkillTreeEvents` |
| `demo/rmuitest/Assets/Scripts/SkillTreeController.cs` | 四态状态机 / 显现 / 悬停出卡 / 单击购买 / 卡片 / 金币 / Toast / Meta 存档 / `LEMON_SKILLTREE_AUTOTEST` 自测 |
| `demo/rmuitest/Assets/Scripts/GameMain.cs` | +1 行 `Behaviours.Register<SkillTreeController>()`（脚本注册表是显式注册） |
| `demo/rmuitest/tools/gen-skilltree-layout.py` | 由 NODES/EDGES 表生成 rml + C# 图常量（RML 头注「勿手改」） |
| `demo/rmuitest/Assets/UI/skilltree.rml` | 重生成：38 节点 / 50 边 id、四态初始 class、节点子环/光标、卡片/货币 id、Toast |
| `demo/rmuitest/Assets/UI/skilltree.rcss` | 四态 class / `.edge.state-*` / 子环光标 / 卡片两行 / Toast / `.bad` |
| `demo/rmuitest/Scenes/SkilltreePreview.scene` | 挂 `SkillTreeController`（class 名，guid 0） |
| `Engine/Ui/UiSubsystem.{h,cpp}` | 手感片：`Context::GetHoverElement` 每帧 diff → `Hover` enter/leave；`SystemInterface::SetMouseCursor` 存名 + `MouseCursorName()` |
| `Editor/App/EditorApp.{h,cpp}` + `EditorAppUiBridge.cpp` | 手感片：GameView 内 cursor 名 → `ImGui::SetMouseCursor(Hand/TextInput)` |
| `Engine/Entry/GameEntry.cpp` | 手感片：运行时 cursor 名 → SDL 系统光标（pointer/text/default） |

**机器面验证**：

1. **C# 编译**：编辑器打开 `demo/rmuitest` → `rmuitest.dll` 重建成功，脚本注册类型 8 个（含 `SkillTreeController`）。
2. **启动自检**：`[skilltree] validate OK（38 节点 / 50 连线）`；无 RmlUi parse / texture 警告。
3. **确定性自测**：`LEMON_SKILLTREE_AUTOTEST=1` → **PASS**，覆盖：
   - 中枢单击激活（免费）+ 4 邻居显现；
   - **单击**购买 n-ammo3 rank1（扣 70）+ 显现 n-bolkey；
   - n-bolkey 事件节点激活 + `[skill-event] unlock.lightning.storm` + 扣 160；
   - n-ammo3 rank2/rank3（单击扣 70×2）+ `state-maxed` + 满级连点零扣费；
   - 金币 0 时 n-bolburst 购买被阻断（rank 0 / 金币不变 / Toast 显示）。
4. **存档往返**：临时开启自测存档 → 第二次启动 `[skilltree] load gold=9629 active=3`，hub/ammo3/bolkey 三节点与显现集合、金币、卡片（已启动）正确回灌；自测存档已清理。
5. **初始态**：无存档时 `ready doc=Assets/UI/skilltree.rml gold=199 selected=n-hub`；截帧 = 仅中枢（灰）+ 金环/光标 + 卡片「指挥中枢 / 未激活 > 激活 / 0 / 0/1 / 点击激活」+ 199 金。
6. **手感片机器验证**：临时 `LEMON_UI_HOVER_PROBE=1` 把画布坐标钉到 `n-hub` 中心 → `[ui-cursor] pointer` + `[skill-hover] enter n-hub`；移出 → `[skill-hover] leave n-hub`。探针未入库（demo 坐标专用）；引擎悬停/光标路径已实证。
7. **代码面**：引擎/编辑器手感片见 §9（Hover/cursor/宿主光标/SDL）；demo 侧资产 + C# + 批文件；C++ 编译零错；`tools/gate.sh l0` **10/10 PASS**（含 imgui-isolation）。**提交拆分注**：引擎片 `Engine/Ui/*` + `Engine/Entry/GameEntry.cpp` 已被并行 M13-b1 提交 `b2db3a5` 携入（混合携带）；S8 自身代码提交 = Editor/App + demo/rmuitest。
8. **真人点击主链（2026-12-01 编辑器 Play 实测；修订前两步版）**：hub 免费激活（gold 199）→ n-ammo3 购买（70 → 129）→ n-plant3 事件节点（90 → 39，`unlock.plant.vine`）；退/进 Play 后 `[skilltree] load gold=39 active=3`（hub / n-ammo3 / n-plant3）——购买、事件、存档回灌全通。**修订后单击版**已由自测 PASS 覆盖；真人手感复验 = 用户窗口。当前本机存档 = 金币 39 / 3 激活；重置 = 删 `demo/rmuitest/.lemon/saves/meta.sav`。

**已知限制 / 后续**：

- 悬停详情/手型光标已在本批手感修订落地（引擎 Hover + cursor 名 + 编辑器/SDL 映射）；只剩真人手感复验。
- 数值目前只进 `SkillTreeStats` + 卡片/日志；rmuitest 无战斗，接战斗归后续。
- 视觉细项：满级金边 vs 选中金环的区分、Toast 淡入、节点环脉冲节奏、`:active` 缩放力度，归 S8b 视觉窗。
- 存档键 `skilltree.*` 在 `Save.Chan.Meta`；重置 = 删 `demo/rmuitest/.lemon/saves/meta.sav`。
