# ADR-025：实体容量 LOD（原生 Swarm 代理 + 粗分离 + 提取并行）

- 日期：2026-11-27（E4+E5 设计批；依据 S3 测量 / S4 低风险批实测）
- 状态：**已采纳（2026-11-27 用户整批追认 D1–D7）**；实现进度：**E4a ✅ / E4b ✅ / E5 ✅（2026-11-27）**，收口批（full 回归/08 登记）待开——以 [S5](../Plans/M9/2026-11-27-s5-capacity-e4e5-design.md) 为准
- 影响：[03-ECS-Runtime](../EngineDesign/03-ECS-Runtime.md) §4 系统表/§6 分离力、[02-Rendering](../EngineDesign/02-Rendering-Vulkan.md) §1 提取、[04-CSharp-Scripting](../EngineDesign/04-CSharp-Scripting.md) §2 批量、[08 路线图](../EngineDesign/08-Development-Roadmap.md) §3 性能场景
- 前置：[S3 测量](../DevLog/2026-11-27-entity-capacity-50k-measure.md) · [S4 E1+E2+E3](../DevLog/2026-11-27-capacity-e1e3-engine.md)

## 背景

用户 2026-11-27 拍板目标：**50k 活跃实体 + 视口子集，稳定 60fps**。测量（CombatL 4096²，
50k 均匀铺开，1800 帧）显示：

- 50k **静态铺开**（FREEZE）= 16.7ms / 60fps（引擎 floor：CSharpBatch 3.2 / scene 7.6 /
  SpatialHash 1.8 / Animator 1.0）；
- 50k **活跃收敛** = 40.7~43.2ms / 23~25fps；`Separation 19~22ms`、`scene 10ms`、
  `CSharpBatch 4.8ms` 是前三大项；`lemon-game` 18.1fps；
- S4 已证明低风险层到顶：E1 事件掩码（启动窗 8ms→0.002）、E3 4 组件单遍（CSharpBatch
  5.46→4.83）有效；E2 `scanBudget` 对收敛怪海**反而更差**（力弱→堆紧→查询贵）。

要达 60fps 必须处理：**每实体分离查询、C# 逐实体 AI、单线程 50k 渲染提取**。

## 决策

### D1 群怪代理 = 新 `SwarmAgent` 组件 + 原生 `SwarmSystem`（推荐）

- 新组件 `SwarmAgent`（运行时/数据双用，字段草案）：`speed / attackRange / attackDamage
  / attackInterval / target / targetTeam / walkClip / attackClip / hurtClip / deathClip`。
- 新原生系统 `SwarmSystem`（管线插在 AI 后、Separation 前）：并行按 chunk 处理
  Transform+Velocity+Health+Meta+Animator+Sprite+SwarmAgent；写追击速度、按距离切
  walk/attack clip、写 flip、按 60 帧节拍聚合近战伤害到目标 Health。
- **不改现有 `Chase`/`AISystem` 语义**（bench-sim 金档不动）；`SwarmAgent` 缺席 = 系统
  零成本整段早退。C# `MobDrive` 保留作小规模/示例路径，demo 的 50k 模式改用 Swarm。
- 备选：扩展 `Chase` 加动画/近战字段（改既有语义 + 金档风险）；C# 批并行（碰 ADR-010
  单域线程确定性）——均不取。

### D2 分离 LOD = 粗格密度力（推荐）

- 新 `SwarmSeparation` 模式（可在 `SeparationSystem` 内按 `SwarmAgent` 存在分流，或独立
  系统）：按 64/128px 粗格统计 count/centroid（并行、固定 chunk 序归并），每代理只取
  3×3 粗格密度/质心算排斥力；O(怪 + 格)，不逐邻居查询。现有 boids 分离保持默认。
- 目标：50k 收敛 `Separation` 19~22 → **<4ms**；视觉堆叠近似（密堆外形略紧），接受。
- 备选：`scanBudget`（S4 已证伪）、只降 `maxNeighbors`（力弱同样反噬）、关闭 mob-mob
  分离（视觉塌成一点）——不取。

### D3 渲染提取 = 视口早剔 + 并行准备（推荐）

- `SceneExtractor::Extract` 尾加可选视图矩形：视口外实体跳过 `SetAll` 写包（渲染层本来
  也剔，但省 50k 次变换/写）；调用方 = 编辑器 GameView / lemon-game（SceneView 仍全量）。
- `RenderableManager::Extract` 的「有效性/插值/包围盒/键槽」准备段按 slot 并行（`World.Jobs`
  或提取器传入 job 系统），排序/分桶仍串行（保序/确定性）；无 Hierarchy 的实体走
  local→world 直拷快径（50k 怪无父级）。
- 目标：50k `scene` 10 → **<6ms**；golden 无渲染面，编辑器 smoke 像素断言不变。
- 备选：只做视口剔除（收敛怪海全在屏时收益有限）、GPU LOD/降分辨率（不解决 CPU 提取）。
- **落地修订（2026-11-27 E5）**：外剔改在 `RenderableManager::SetExtractView`（多视口
  并集 + margin）的**准备期**做（0xFF 哨兵），而不是跳过 `SceneExtractor::SetAll`——
  后者会让失视实体 cur/prev 停在旧值，再入视口时插值拉丝一帧；准备期剔除不影响
  SetAll 的双缓冲基线。准备/剔除/计数/scatter 均并行（串行前缀保桶内实体序），
  排序串行但「order 全同 + seq 单调」整桶跳过。实测 scene 9.7→6.1ms（600 帧 5.4ms），
  总帧 15.4ms/65fps；[E5 DevLog](../DevLog/2026-11-27-capacity-e5-extract-parallel.md)。

### D4 演示消费与伤害反馈（推荐）

- `LEMON_COMBAT_ACTIVE` 与正常 20 波 mob 都走 Swarm 路径（C# MobDrive 保留 A/B 开关）；
  `CombatDirector.SpawnMob` 挂 `SwarmAgent`（walk/attack/hurt/death clip id 由 CombatConfig 给）。
- 玩家受击：Swarm 系统只写玩家 `Health`，C# `PlayerBrain` 比较 `_lastHp` 变化触发闪白/
  `Fx.Text`/血条（不新增事件、不改既有 Hit/Death 语义）。
- 备选：新 `MeleeHit` 事件（新增事件类型 + 掩码位）；`Hazard` 挂每只怪（50k 查询/Hitbox
  爆炸）——均不取。

### D5 确定性与回放（推荐）

- Swarm/分离/提取的准备段全部固定 chunk 序归并；无 RNG；`SwarmAgent` 组件入 StateHash
  （参数+冷却）；新系统注册在表尾、既有系统 RNG 子流 id 不变。
- 既有场景无 `SwarmAgent` = 零行为/零哈希变化 → bench-sim/script 金档三档应保持
  `mismatches=0`；demo 无金档。

### D6 标识与预算（推荐）

- `SwarmAgent` = 组件 id **37**（现 36）；`Swarm` 系统 = #22（现 21）；`SwarmSeparation`
  若独立再 +1（尽量并入既有 slot）。
- **native API vtable 61 不新增槽**；C# 侧 `ComponentTable`/LayoutTables 尾加 `SwarmAgent`
  （demo 需要 SetComponent）；`script-tests` 组件布局/注册计数随 +1。
- 单批 ≤2k 行/≤3 天：E4a（组件+系统+SDK+tests）→ E4b（粗分离）→ E5（提取）三批。

### D7 验收（推荐）

| 场景 | 门 |
|---|---|
| 50k 活跃收敛 1800 帧（CombatL，`--bench-scene`） | avg **≤16.7ms / ≥60fps**；`Separation <4ms`、`CSharpBatch <1ms`、`scene <6ms` |
| 50k 静态铺开 1800 帧 | ≥60fps（不回退） |
| 正常 20 波 / S·M·L smoke | `=> OK` + `editor-smoke PASS`，视觉/计数不漂 |
| 金回放三档 | `mismatches=0`（无 Swarm 的既有场零重录） |
| 回归/单测/script-tests | 升级后全绿（新增 checks 随批上调） |
| `Engine/` 默认路径 | 无 `SwarmAgent` 场景零成本/零 diff 行为 |

## 后果

- 正向：50k 收敛有明确路径；原生系统把 C# 逐实体 AI 与逐邻居分离从热路径移除；
  渲染提取按视口/并行化，编辑器与运行时同收益。
- 代价/风险：新增组件/系统/管线位置（回放兼容需 default-off 验证）；粗分离是视觉近似；
  `RenderableManager` 并行准备需锁界（只在准备段，不碰 Create/Destroy）；SDK 布局表 +1
  需同步 script-tests/编辑器 Inspector。
- 未做：GPU 侧 LOD/降分辨率、粒子/灯光的 50k 扩展、C# 批并行（ADR-010 另议）。

## 参考

- 测量：[2026-11-27-entity-capacity-50k-measure.md](../DevLog/2026-11-27-entity-capacity-50k-measure.md)
- S4：[2026-11-27-capacity-e1e3-engine.md](../DevLog/2026-11-27-capacity-e1e3-engine.md)
- 设计批：[S5](../Plans/M9/2026-11-27-s5-capacity-e4e5-design.md)
- 现有 AI/分离/提取：`Engine/Systems/Systems.cpp` #4/#6/#7/#8/#13、`Engine/Renderer/SceneExtractor.cpp`、`RenderableManager`
