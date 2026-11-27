# 2026-11-27 — 50k 容量 E4a：原生 SwarmAgent / SwarmSystem

Status: **机器面 done（2026-11-27）**——`CSharpBatch` 4.8 → **0.096ms** 达成；正常
20 波 `ai=swarm` smoke OK；E4b（粗分离）/E5（提取并行）待开。设计：
[ADR-025](../ADR/ADR-025-Entity-Capacity-LOD.md)（D1–D7 已追认）·
[S5 批文件](../Plans/M9/2026-11-27-s5-capacity-e4e5-design.md)。

## 1. 实现（ADR-025 D1/D5/D6）

| 层 | 内容 |
|---|---|
| 组件 | `SwarmAgent`（id **37**，32B）：speed/attackRange/attackDamage/attackInterval/walkClip/attackClip/target；`REGISTER_ED_PRESENT`（**空池不入哈希** = 金档零重录）；C# `Components`/`LayoutTables` 尾加 |
| 系统 | `SwarmSystem`（#4.5，AI 后/Separation 前）：并行 grain 256；追击/停步、walk/attack clip 切换、flip、近战伤害按 chunk 序归并后一次写 target Health；无 `SwarmAgent` 整段零成本 |
| demo | `SpawnMob` 默认挂 SwarmAgent（target=玩家）；正常 20 波 + 容量档都走 Swarm；`LEMON_COMBAT_MOBDRIVE=1` 回退 C# MobDrive A/B；容量档跳过剑/火球批量系统（省 50k Transform gather） |
| 玩家反馈 | Swarm 直写 Health → `PlayerBrain` 按 `_lastHp` diff 触发闪白/飘字/受击段（C# MobDrive A/B 同步基线不双发） |
| 剑网格 | `MobGridSystem` 独立回归（normal 注册；容量档无剑跳过；MobDrive A/B 自带填充） |

**踩坑**：容量档首批 250 只怪在玩家 `Start` 之前孵化（target=0），v1 单目标只取
`pool[0]` → 整个 Swarm 早退（50k 实测 Swarm 0.001ms / Separation 5.4ms 的“假活跃”）。
修法 = 取**首个有效 target**；50k 活跃恢复到 Separation 19.5 / Swarm 0.72。

## 2. 实测（50k 活跃收敛，CombatL，1800 帧）

| 指标 | S4（C# MobDrive） | E4a（原生 Swarm） |
|---|---|---|
| avg / fps | 43.18ms / 23fps | **36.30ms / 28fps** |
| CSharpBatch | 4.825ms | **0.096ms**（容量档无剑/火球系统） |
| Swarm | — | **0.722ms**（50k，max 20.1 首帧） |
| Separation | 21.995ms | 19.542ms（E4b 目标） |
| SpatialHashRebuild | 1.781 | 1.594 |
| Animator | 1.067 | 1.118 |
| Movement | 0.351 | 0.302 |
| scene | 10.24 | 9.97（E5 目标） |

总下降 ~6.9ms；剩余 = Separation 19.5 + scene 10 + 固定项，E4b/E5 分别目标 <4 / <6。

## 3. 门禁

- engine-tests **36,071** checks OK（+11：Swarm 追击/动画/flip/聚合/空池/系统序/目录数）。
- script-tests **2,151** checks OK（+32：布局 38 comps / 166 fields 全对拍；Quad 4 组件探针保留）。
- 正常 20 波 `--smoke --play --frames 600`：`ai=swarm`，`kills=9994 nativeKills=9994
  hits=20252 swordHits=18669 orbHits=1583 => OK` + `editor-smoke PASS`。
- 金回放三档 **PASS**：`m7b-p1-sim-st` / `m7b-p1-sim-mt` / `m8b1-script` 全部
  `mismatches=0`（`SwarmAgent` 空池免哈希 + 新系统无 RNG/无组件；`vtable 61` 不变）。
- vtable **61 不变**；组件 id 37 / 系统 22（`component/system` 计数同步 tests）。

## 4. 下一步

E4b 粗格密度分离（Separation 19.5 → <4ms）→ E5 提取并行（scene 10 → <6ms）→ 50k 收敛
复测 ≤16.7ms。E4a 只收 CSharpBatch 与「原生 AI 路径」本身；60fps 未达成。
