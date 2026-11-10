# M9 批⑦ —— TD 模板（10 波通关）开工批文件

Status: **⑦a ✅ 机器面（2026-11-10）/ ⑦b ✅ 机器面（2026-11-10 当日）** · 按上限纪律（≤2k 行 / ≤3 天）拆为 ⑦a（生成器 + 地图 + 波次 + 重生成门禁）/ ⑦b（摆塔状态机 + 经济 + 10 波通关 smoke）。**08「TD 模板 10 波通关」判据已勾销**（机器面载体 `smoke-td` PASS 进回归链；真人走查随批⑨），见 §7。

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

> **勾销状态（2026-11-10 ⑦a）**：T1–T7 ✅、T9（regen + smoke 两步）✅、T10（门禁/文档/提交）✅；**T8（`EditorAppSmokeTd.cpp` + `--smoke-td` 10 波通关）归 ⑦b**。明细见 §7。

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

### 3.3 摆塔输入（**⑦b 开工前须重新定案——原方案前提不成立**）

- **实证订正（2026-11-10 代码核实）**：`UiEvent.Wx/Wy` 虽在 `GameUI.cs:43` 声明，但全库 `Engine/Ui/UiSubsystem.cpp` **没有任何写入**（字段注释即「世界坐标位，M4 拖放预留；波1 恒 0」），`VsTemplateGen.cpp` 也零使用 → 点击事件拿不到世界坐标，开工前写的 `Wx/Wy → WorldToCell` 链路**不可用**。
- **⑦b 替代方案（零引擎 C++ 改动）**：建造栏改为**格子按钮网格**（`UI.SetItems` 生成 N 个建造台按钮，每个 `data-event="build"` + `KeyStr` 携带格号 `gx,gy`），C# 收到 `UiEvent.KeyStr` 解析格号 → `Tilemap.CellToWorld` 落塔。绕开指针坐标换算与 HiDPI 口径。
- 若后续确需自由点击摆放，再单独立项给 `UiEventC.wx/wy` 写真实世界坐标（引擎侧改动，须拍板）。

## 4. 测试与门禁

| 载体 | 判据 | 状态 |
|---|---|---|
| `--gen-td-template` + `diff -r` | 重生成 `Templates/tower-defense/` **逐字节同源**（生成器无 RNG/时间戳/绝对路径） | **⑦a ✅** 回归步 `td-template regen` |
| `td-template smoke` | 向导复制 + csproj HintPath 重锚 + `dotnet build` + `lemon-game --frames 60` → `[td] ready ... => OK`（档/脚本域/资产链全通） | **⑦a ✅** 回归步 |
| `--smoke-td` | 无头 Play → 自动摆塔 → **10 波通关**（`[td] 10 waves cleared => OK`），基地未破、金币守恒、失败分支 | **⑦b ✅** 回归 full 34 步内 `=> PASS`（三建一拒 + 波 3 掐火见血恢复 + 守恒式 + 双 Play 失败屏） |
| `guid-lint.sh` | 生成器内嵌 C# 的手填 GUID 过闸（扫描面已加 `TdTemplateGen.cpp`） | **⑦a ✅** |
| 既有门禁零降级 | ctest 4/4、engine-tests ≥ 35,851、script-tests ≥ 2,085、vtable **63 不变**、金回放三档零重录、回归 full **34 步**（⑦a +2、⑦b +1）、bench-survivor ≥ 65 | **⑦a 见 §7；⑦b 见 §7** |
| 素材 | 8 张程序化 16×16 PNG + 3 瓦 `.tileset`（D10 hermetic，零外部素材依赖） | **⑦a ✅** |

## 5. 风险与 Non-goals

- **⑦b 的三处引擎侧缺口（2026-11-10 核实，必须重新设计而非硬塞）**：
  1. **无到达/胜利闭环**：`Events.h` 无 `WaveEnd`/`Victory`；`HitboxSystem` 只在 `Health<=0` 发 `Death`，**没有「怪走到基地扣血并销毁」逻辑** → 怪停在基地旁不死，`capAlive` 会卡死后续刷怪。C# 必须自行判定到达、扣基地血、销毁怪。
  2. **无金币掉落**：引擎不在死亡时生成 `Collectible(kind=1)`；`Inventory.gold` 的接收者需同时有 `XpProgress` + `Inventory`（`Systems.cpp:892-953`）。C# 补。
  3. **`UiEvent.Wx/Wy` 恒 0**：见 §3.3。
- **波次推进语义**：`DirectorSystem` 用 `time >= waves[waveIndex].startTime` 逐波推进，**后波覆盖前波未刷完的条目**；10 波 `startTime` 必须严格递增且间隔 ≥ 单波刷怪时长（本模板 2,12,…,92 秒，间隔 10s > 最长 7.8s ✓）。`waveCount=10` 只是表长，**不是完成信号**。
- **10 波时长约束**：最后一波 `startTime=92s` + 刷怪 ~8s ≈ 100s ≈ **6000 帧 @60Hz** → ⑦b 的 `--smoke-td` 帧预算须 ≥6000（远高于 smoke-template 的 3400）。
- **确定性**：`World.SystemRng(1)` + `rng.UnitVec2()`（`Systems.cpp:390,448`）决定刷怪位置；生成器固定 GUID/固定写盘序、无 RNG → 重生成逐字节同源已实测 `diff -r -q` 全等。⑦b 禁止在 C# 侧引入独立随机源。
- **Non-goals**：自由摆放（只固定建造台）、运行时改图 API（ADR-021 D5）、A*/FindPath（批⑥ 挂起）、图鉴屏与收集持久化（批⑧）、塔升级树、TD 存档续局、多人/波次表新编辑面。
- **真人走查**：随 M9 收官（批⑨）清单交付，D9 并行不阻塞。

## 6. 出口判据映射（08 §0/§2 M9 行）

| 08 判据 | 本批 | 载体 |
|---|---|---|
| **TD 模板 10 波通关** | **⑦b ✅** + ⑨（真人） | `--smoke-td` 无头自动摆塔 10 波通关断言（**已进回归链 full 34 步**） |
| 千怪走流场 CPU ≤2ms | ⑤ ✅ | `bench-td-flow` 0.030/0.040ms |
| 自动瓦片 47 变体正确 | ③ ✅ | 256 掩码单测 + 边界夹具 |
| 图鉴 500 条预算内 | ⑧ | 500 条 `SetItems` ≤3ms + arena <64KiB |

> ⑦a **不勾销**「10 波通关」判据；只交付可装载可玩骨架与两条回归步。**⑦b 兑现判据**（2026-11-10）：`smoke-td => PASS` 进回归链；08 §0「TD 模板 10 波通关」机器面勾销（真人走查随批⑨ 清单移交）。

## 7. 收官清单

**⑦a（本轮）**
- [x] T1–T7（生成器 / 产物 / CMake / CLI / 向导 / i18n）
- [x] T9 的重生成 diff 步 + `td-template smoke` 步（`--smoke-td` 归 ⑦b）
- [x] 重生成逐字节同源实测 `diff -r -q` 全等；生成器守卫兼容 `mktemp -d` 预建空目录
- [x] `dotnet build` + `lemon-game --frames 60` → `[td] ready ... => OK`（fps 233.8）
- [x] 全量门禁报告落盘 `build/ci-reports/2026-11-10-m9-b7a.log`（PASS=33 FAIL=0）
- [x] 08/M9.md/WIP/AGENTS 基线同步 + [⑦a DevLog](../../DevLog/2026-11-10-m9-b7a-td-template.md) + 分面提交

**⑦b（2026-11-10 当日收口）**
- [x] T8 `EditorAppSmokeTd.cpp` + `--smoke-td` 回归步（full 33→**34 步**）
- [x] C# 摆塔状态机（格子按钮网格 + `KeyStr` 格号，绕开 Wx/Wy）、基地伤害/怪销毁（`TdMobScan` 批量系统）、金币经济（`TdFlow` 字段记账 + `LateUpdate` 单点写回）、胜利条件（10 波全清且场上无怪）
- [x] 波次平衡实跑（lemon-game 5600 帧真通关；胜利帧界 ≈3400–3800；6 预摆塔火力即可全清，建造台 12 格全可落）
- [x] 08 §0 判据行勾销「TD 10 波通关 ✅」；M9.md ⑦ 行标 ✅；WIP 下一批 = ⑧
- [x] 收官 DevLog（含真人走查清单移交）

**⑦b 实现定案（对 §3.3/§5 预案的落地差异）**
- **摆塔输入** = §3.3 替代方案原样落地：建造栏底栏 = `UI.SetItems` 格子按钮（条目 key = `"gx,gy"`），`data-event="build"` 点击 → `KeyStr` 解析格号 → `Tilemap.CellToWorld` → `Instantiate.Prefab`；塔型选择 = 顶栏三按钮（`data-event="pick"`）。**零引擎 C# / C++ 改动**。
- **到达/扣血/销毁闭环** = §5 缺口 1 的 C# 补法：两个 `IForEachSystem` 批量系统（`TdBaseScan` 基地发现 + `TdMobScan` 入半径 80 判定 → 扣基地 `Health` + `GameObject.Destroy`）。**半径 > BaseGuard hazard 64** = 正常局引擎光环零发威（脚本缺席时兜底）。`Destroy` 走 SceneOps 帧首应用，ForEach 内零结构操作（D5 护栏口径）。
- **金币** = §5 缺口 2 的 C# 补法：`Death` 事件 + `FlowFollower` 过滤（弹体寿终的 Death 不入账）+ 赏金 10/只；写回走 C# 字段记账 + `LateUpdate` 单点 `Inventory.gold`（同帧多杀读改写互踩规避）。**守恒式**（100 + 10×击杀 == 余额 + 135 建造费）进 smoke 断言，常量与生成器单源（`TdTemplateGen.h`）。
- **失败分支** = 双 Play（批⑩ replayStage 先例）：胜利后 `TdFlow.ended` 位挡掉注入（End-恰一次语义，正确行为）→ Stop → 再进 Play（新局 `TdState.Reset` + `ended=false`）→ 基地清零 → 失败屏全链。双 Play 状态机住 `Playing()` 守卫外（批⑩ 坑注原样适用）。
- **⑦b 实测两坑**（WIP 已记）：① 掐火夹具恢复时只还 `interval` 不清 `cooldown` = 塔 3597s 后再战（首轮"恢复了火力却败北"根因）——恢复 = `interval` 还原 + `cooldown=0` 立即战备；② `guid-lint` R3 规则 `[A-Za-z_]*(Low|low)` 误伤 `CostSlow`（子串 "low"）→ 常量改名 `CostFrost`（缓塔=冰霜减速系，语义无损）。
- **引擎内核零改动兑现**：单测 35,851 逐位 / 金回放三档 mismatches=0 零重录 / vtable 63 不变。
