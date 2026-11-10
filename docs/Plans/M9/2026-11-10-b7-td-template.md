# M9 批⑦ —— TD 模板（10 波通关）开工批文件

Status: **待开工（2026-11-10 review 重排后提前为关键链下一批）** · 预估 2–3 日 · 上限纪律 ≤2k 行 / ≤3 天，超限按 ⑦a（生成器 + 地图 + 波次）/ ⑦b（摆塔 + 经济 + smoke）拆分。

> 立项依据：[08 路线图 §2 M9](../../EngineDesign/08-Development-Roadmap.md) 出口判据「TD 模板 10 波通关」；[M9.md](./M9.md) §2 批次表 ⑦ 行；[ADR-021](../../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md)（D1/D2/D3/D5/D7/D8/D10 消费面）；[2026-11-10 review 重排](../../DevLog/2026-11-10-m9-b5-review-fixes.md)（批⑥ 收缩、批⑦ 提前）。
>
> **为什么提前**：M9 前 6 批（⓪①Q1②③④⑤）全部是引擎/编辑器地基，08 四条判据只兑现 2 条、零可玩交付。本批是段内第一个「开箱即用的游戏」交付物，优先级高于任何查询 API / 作者工具收尾。

## 0. 段位与边界

- **只消费不新建引擎类型**：波次 = `WaveDirector` 组件（ADR-012 D2）、怪 = `FlowFollower` + `Health` + `Mover`（批⑤）、地形 = `TilemapData`（①②③）、塔 = prefab + 脚本字段（ADR-020 / [demo/td-author-path](../../../demo/td-author-path/README.md)）、UI = RmlUi `UIDocument`（M6b）、收集 = `Save.Chan.Meta`（06 §10）。
- **零引擎 C++ 改动**（目标）：批⑦ 应全部落在 `Editor/Templates/` + `Templates/` + `Editor/App/` smoke 夹具 + 回归脚本 + 文档。若实现期发现必须动引擎内核，先登记再拍板。
- **不依赖批⑥**：`Lemon.Nav` / A* / FindPath **尚未落地**（[ADR-021 S4 修订注记](../../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md) 已挂起）。防封路改由生成器**固定建造台 + 预铺开放通道**保证，见 §3.1 / §5。

## 1. 现状盘点（2026-11-10 代码核实）

| # | 已有（可直接消费） | 落点 |
|---|---|---|
| 1 | `WaveDirector` / `WaveDef` / `WaveEntry`（16 波 ×4 条目）、`DirectorSystem` 消费并发出 `WaveStart`/`Spawn` | `Engine/Components/BehaviorComponents.h:126-152`、`Engine/Systems/Systems.cpp:373-478` |
| 2 | `FlowFollower` / `NavGoal` / `NavBlocker`（id 34–36）+ `NavigationSystem` 摊销重建 | `Engine/Components/BehaviorComponents.h:156-164`、`Engine/Systems/Systems.cpp:704-762` |
| 3 | `Health` / `Shooter` / `Projectile` / `Spawner` / `Collectible`（kind 1 = 金币）；`Inventory.gold`；`HitboxSystem` 发 `Death` | `BehaviorComponents.h:13,44,53,82,99`、`GameplayComponents.h:41-46`、`Systems.cpp:951-953,981-1082` |
| 4 | `TilemapData` + `Lemon.Tilemap`（`IsWalkable`/`WorldToCell`/`CellToWorld`）+ `.tileset` 自动瓦片素材 | `Engine/ECS/Tilemap.h`、`Engine/Scripting/dotnet/Lemon.SDK/Tilemap.cs:31,34,47`、`Samples/Assets/autotile-ground/` |
| 5 | `Instantiate.Prefab(guidHex, Vec2)` / `Prefab(AssetRef, Vec2)`；`GameObject.GetComponent/SetComponent`；`LemonBehaviour.Subscribe` | `Lemon.SDK/Assets.cs:42,50`、`GameObject.cs:38-127` |
| 6 | `UI.Events.Subscribe(Action<UiEvent>)` + `UiEvent.Wx/Wy`（点击世界坐标）、`UiEventKind.Click`；`UI.SetItems/Show/SetText` | `Lemon.SDK/GameUI.cs:249-259,22-25` |
| 7 | `Save.Chan.Meta` + `col.<id>.state/count`；`Events.Subscribe`/`GameEventMsg`；`Time` | `Lemon.SDK/Save.cs:11,28,32-56`、`Events.cs:28-77`、`Time.cs` |
| 8 | 模板生成器骨架与向导分支（vs-survivor 先例） | `Editor/Templates/VsTemplateGen.h/.cpp`（`GenerateVsTemplate:2013`）、`Editor/App/EditorAppChrome.cpp:941-982`、`Editor/Assets/ProjectWizard.cpp:99-151` |
| 9 | 重生成逐字节同源机制（固定 GUID 常量 + `spriteIdBase` + 整目录 `remove_all` 重建 + `--gen-vs-template` per-file diff） | `VsTemplateGen.h:13-69`、`Editor/App/EditorApp.cpp:245-250`、回归 `tools/editor-regression.sh` |
| 10 | 塔 prefab 与脚本字段作者路径样例（**仅 1 塔、8 字段，无地图/波次/经济/基地**） | `demo/td-author-path/Prefabs/Tower.prefab`、`Assets/Scripts/TowerBrain.cs` |

| 缺口（本批新建） | 说明 |
|---|---|
| 地图 / 三塔 / 10 波表 / 经济 / 基地 / 胜利条件 | `Templates/` 下只有 `vs-survivor`，无 TD 数据 |
| C# 摆塔状态机 | 无鼠标坐标 API（`Input.cs` 只有 `GetButton`/`Axis`），点击须走 `UI.Events` 的 `Wx/Wy` |
| `[td] 10 waves cleared` 机器可读胜利行 | 引擎侧无胜利条件，需 C# 统计 `WaveStart`/`Death` + 基地 `Health` |
| `--smoke-td` / `--gen-td-template` | `Editor/EditorEntry.cpp:25-33,89-90` 尚无旗标 |

## 2. 文件级分解（开工前勾销用）

| T | 文件 | 改动 | 预估 |
|---|---|---|---|
| T1 | **新增** `Editor/Templates/TdTemplateGen.h` | `GenerateTdTemplate(ctx, spriteIdBase, outRoot)` + TD GUID 常量单源（对齐 `VsTemplateGen.h:13-69` 口径，`tools/guid-lint.sh` 可扫） | ~80 |
| T2 | **新增** `Editor/Templates/TdTemplateGen.cpp` | 程序化地图（40×24 / cell 32，S 形开放通道 + 固定建造台格）、三塔 prefab、10 波 `WaveDirector` 数据、基地 `NavGoal` + `Health`、内嵌 C#（`WriteGameSources` 同款 raw string）——**C# 源的唯一真源** | ~900–1300 |
| T3 | **新增** `Templates/tower-defense/`（生成产物入库） | `project.lemon`（`entryScene=Scenes/MainMenu.scene`）、`Scenes/*.scene`、`Prefabs/*.prefab(.meta)`、`Assets/Scripts/*.cs` + `Game.csproj`、`Assets/*.rml`、`Assets/*.png(.meta)`；程序化/CC0 素材（D10，THIRD_PARTY 登记） | 生成物 |
| T4 | `Editor/CMakeLists.txt:91` | `TdTemplateGen.cpp` 入编 | 1 |
| T5 | `Editor/EditorEntry.cpp:25-33,89-90`、`Editor/App/EditorApp.h:78-112` | `--gen-td-template` / `--smoke-td` 旗标 + `AnySmokeMode` 纳入 | ~12 |
| T6 | `Editor/App/EditorApp.cpp:240-251` | 生成器调用接线 + `spriteIdBase` 口径同 vs-survivor | ~10 |
| T7 | `Editor/App/EditorAppChrome.cpp:941-982`、`Editor/Strings/{zh-CN,en}/chrome.json:94-96` | 向导第 3 分支「tower-defense」（i18n 双语） | ~10 |
| T8 | **新增** `Editor/App/EditorAppSmokeTd.cpp` | 无头 Play + 逐帧自动摆塔输入注入（复用 `EditorAppSmokeTpl.cpp:237,262` 的 Play/帧注入骨架）+ 10 波通关 verdict，打印 `[td] 10 waves cleared => OK` | ~250–350 |
| T9 | `tools/editor-regression.sh`（`full` 段 `:165-215` 附近 + 残留守卫 `:32`） | 新增 2 步：`--smoke-td` grep_step（回归 full 31→33 步）、`--gen-td-template` 重生成逐字节 diff 步；旗标纳入 stale guard | ~20 |
| T10 | `docs/Plans/M9/2026-11-10-b7-td-template.md`（本文件）+ 收官 DevLog + `M9.md`/`08`/`WIP`/`AGENTS.md` 基线同步 | 判据勾销、门禁落账 | ~120 |

## 3. 关键设计（开工即按此定，变更走修订注记）

### 3.1 地图与防封路（替代 ADR-021 S4 的 IsReachable）

- 40×24 单层 terrain（D5），程序化铺 `.tileset`：一条 **S 形开放通道**（宽度 ≥2 格）从出生点通到基地；通道两侧预置 **固定建造台格**（`solid=false`、仅这些格允许落塔）。
- **塔不可落在通道格**（C# 侧 `IsBuildable` 查生成器写死的建造台格集，或 `Tilemap.IsWalkable` + 通道掩码），因此「摆塔封路」在构造上不可能发生 → 无需 `IsReachable`/A*。
- 怪 = 纯 C++ 组件 `FlowFollower` + `Health` + `Mover`，走批⑤ 流场；基地 = `NavGoal` 实体（可占不可走，D-⑤b 语义已定）+ `Health`。
- **D7 维持**：`DirectorSystem` 的 `Spawn` 不解析 `scripts[]`，故怪不能挂脚本；塔走 `Instantiate.Prefab`（解析脚本）天然不受影响。

### 3.2 三塔 / 10 波 / 经济

- 三塔 = 三个 prefab，差异落在 `Shooter` 字段（射速/伤害/弹速/射程）与 `TowerBrain.cs` 的 8 个 `[ShowInInspector]` 字段（复用 td-author-path 作者路径）；第 3 塔首版可只做数值差异，表现层差异化留批⑧。
- 10 波填 `WaveDirector` 组件数组（前 10 波有效，其余空），`DirectorSystem` 原样消费（D8）。
- 经济 = `Collectible(kind=1)` 掉金币 → `Inventory.gold`（`Systems.cpp:951-953`）；C# 建造扣费走 `GameObject.SetComponent<Inventory>`；跨局收集数落 `Save.Chan.Meta` 的 `col.<id>.state/count`（批⑧ 图鉴共用）。
- 胜利 = C# 统计第 10 波 `WaveStart` 后所有怪 `Death` 且基地 `Health > 0` → 输出 `[td] 10 waves cleared`；失败 = 基地 `Health <= 0`。

### 3.3 摆塔输入（无鼠标 API 的绕行）

- SDK `Input.cs` **没有指针坐标**；点击走 RmlUi：`UI.Events.Subscribe` → `UiEvent.Wx/Wy`（屏幕坐标）→ `Tilemap.WorldToCell`（需先经视口/`ScreenToWorld` 换算，口径对齐 smoke-light 的 HiDPI 换算）。
- 建造栏三按钮 = `UI.SetItems` + `UiEventKind.Click`；选中塔种 → 下一次地图点击落塔。`--smoke-td` 用 `SetInputOverride` 注入同一条 UI 事件链，不另开引擎侧鼠标 API。

## 4. 测试与门禁

| 载体 | 判据 |
|---|---|
| `--smoke-td`（新增回归步） | 无头 Play → 逐帧自动摆塔 → **10 波通关**（`[td] 10 waves cleared => OK`）；基地未破、金币收支守恒、失败分支另跑一次 |
| `--gen-td-template` + per-file diff | 重生成 `Templates/tower-defense/` **逐字节同源**；`second-project ids identical` 断言扩展（`EditorAppSmokeTpl.cpp:824-845`） |
| `guid-lint.sh` | T2 内嵌 C# raw string 里的手填 GUID 全数过闸（`tools/guid-lint.sh:18-21`） |
| 既有门禁零降级 | ctest 4/4、engine-tests ≥ 35,851（绊线 35,800）、script-tests ≥ 2,085、vtable **63 不变**、金回放三档 `mismatches=0`、回归 full 33/33（新增 2 步）、bench-survivor ≥ 65 |
| 素材 | `tools/gen-autotile-assets.mjs --check` 产物 99 件（`Samples/Assets/autotile-ground/` 同款口径）；CC0/程序化素材 THIRD_PARTY 登记（D10） |

## 5. 风险与 Non-goals

- **确定性**（最大风险）：10 波消费 `World.SystemRng(1)` + `rng.UnitVec2()`（`Systems.cpp:390,448`），新增 prefab/实体创建序或额外 RNG 调用会打破重生成逐字节与两跑 verdict → 生成器固定 GUID 常量、固定创建序，禁止在 C# 侧引入独立随机源。
- **输入换算**：`UiEvent.Wx/Wy` → 世界坐标必须走与 smoke-light/smoke-tile 一致的 HiDPI 口径（`LEMON_NO_HIGHDPI=1` 回归钉 1×），否则点击落格偏移。
- **无胜利条件 / 无鼠标 API**：见 §3.2/§3.3，均用既有 RmlUi + C# 逻辑闭环，**不新增引擎 C++ 能力**。
- **Non-goals**：自由摆放（只固定建造台）、运行时改图 API（ADR-021 D5）、A*/FindPath（批⑥ 挂起）、图鉴屏与收集持久化（批⑧）、塔升级树、TD 存档续局、多人/波次表新编辑面。
- **真人走查**：随 M9 收官（批⑨）清单交付，D9 并行不阻塞。

## 6. 出口判据映射（08 §0/§2 M9 行）

| 08 判据 | 本批 | 载体 |
|---|---|---|
| **TD 模板 10 波通关** | ⑦（机器）+ ⑨（真人） | `--smoke-td` 无头自动摆塔 10 波通关断言（进回归链）+ 真人走查清单 |
| 千怪走流场 CPU ≤2ms | ⑤ ✅ | `bench-td-flow` 0.030/0.040ms（已兑现） |
| 自动瓦片 47 变体正确 | ③ ✅ | 256 掩码单测 + 边界夹具（已兑现） |
| 图鉴 500 条预算内 | ⑧ | 500 条 `SetItems` ≤3ms + arena <64KiB |

## 7. 收官清单

- [ ] T1–T10 逐项勾销（本文件 T 表）
- [ ] 三源同步（生成器内嵌 C# / `Templates/tower-defense/` / `demo/` 若有副本）逐字节一致
- [ ] 门禁实测数字 + `--smoke-td` 报告落盘 `build/ci-reports/`
- [ ] 08 §2 M9 段 + §0 判据行勾销「TD 10 波通关 ✅」；M9.md ⑦ 行标 ✅；WIP 下一批 = ⑧
- [ ] 收官 DevLog（含真人走查清单移交）
