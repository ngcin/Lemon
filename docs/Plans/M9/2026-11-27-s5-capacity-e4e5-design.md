# M9 段后支持批 S5 —— 50k 容量 E4+E5（原生 Swarm + 粗分离 + 提取并行）

Status: **收批 ✅ 机器面 2026-11-27**（50k 活跃 36.30→**15.41ms / 28→65fps**；静态 **11.18ms/89fps**；scene 9.73→**6.14**、Separation 19.54→**2.74**、CSharpBatch 0.096；engine 36,085 / script 2,151 / 金回放三档 / quick 9/9 / full **44/47**（2 负载抖动隔离复跑绿 + makensis 环境）；[E4a](../DevLog/2026-11-27-capacity-e4a-swarm.md) · [E4b](../DevLog/2026-11-27-capacity-e4b-coarse-separation.md) · [E5](../DevLog/2026-11-27-capacity-e5-extract-parallel.md) · [收批](../DevLog/2026-11-27-s5-closeout.md)）。ADR-025 **D1–D7 已整批追认**；真人观感走查 = 用户窗口。

> 目标（用户 2026-11-27 拍板）：**50k 活跃 + 视口子集，稳定 60fps**。
> 前置数据：[S3 测量](./2026-11-27-s3-entity-capacity-measure.md)（50k 活跃收敛
> 40.7~43.2ms/23~25fps；Separation 19~22 / scene 10 / CSharpBatch 4.8）+
> [S4 E1+E2+E3](./2026-11-27-s4-capacity-e1e3.md)（低风险层到顶，E2 scanBudget 证伪）。

## 0. 设计定形

- **ADR-025 提案**：[`ADR-025-Entity-Capacity-LOD.md`](../ADR/ADR-025-Entity-Capacity-LOD.md)
  D1–D7：
  - D1 新 `SwarmAgent` 组件 + 原生 `SwarmSystem`（替代 50k 场 C# MobDrive；现有 Chase/AISystem 不动）。
  - D2 粗格密度分离 LOD（`Separation` 19~22 → <4ms；现有 boids 默认不变）。
  - D3 `SceneExtractor` 视口早剔 + `RenderableManager` 并行准备（scene 10 → <6ms）。
  - D4 demo 消费（place 组件；玩家受击用 Health diff 反馈，不新增事件）。
  - D5 确定性/回放（固定 chunk 序、无 RNG、default-off；金档三档零重录）。
  - D6 标识（组件 id 37 / 系统 #22；vtable 61 不新增；SDK 布局表 +1）。
  - D7 验收（50k 收敛 ≤16.7ms / ≥60fps；静态不回退；20 波 smoke；金档；回归）。
- **待追认点**：D1（新组件 vs 扩 Chase）、D2（粗格 vs 其它）、D3（并行准备 vs 只剔）、
  D4（health diff vs 新事件）、D2/D3 的视觉近似接受度。**推荐整批按 ADR 推荐列追认**。

## 1. 实现批次（≤2k 行/批，拆三批）

| 批 | 内容 | 预估 | 出口判据 |
|---|---|---|---|
| **E4a** `swarm-agent` | `SwarmAgent` 组件（id 37）+ `SwarmSystem`（#22，AI 后/Separation 前）+ C# `Components/LayoutTables` 尾加 + demo `SpawnMob` 挂组件 + 正常 20 波切换 Swarm（C# MobDrive 留 A/B env）+ 单测（追击/动画切段/flip/近战聚合/缺组件零成本） | 1–2 日 | **✅ 2026-11-27**：50k CSharpBatch **0.096ms**（<1 达成）/ Swarm 0.722ms；20 波 `ai=swarm` smoke OK；golden 三档 PASS；[DevLog](../DevLog/2026-11-27-capacity-e4a-swarm.md) |
| **E4b** `swarm-separation` | 粗格密度分离（`SeparationSystem` 按 `SwarmAgent` 分流或新系统；3×3 粗格 count/centroid，固定 chunk 序归并）+ 单测（对称/密度衰减/确定性） | 1 日 | **✅ 2026-11-27**：50k 收敛 `Separation` **2.895ms**（<4 达成）；总帧 36.30→19.21ms/52fps；截图堆叠可接受（[Baselines](../Baselines/2026-11-27-capacity-e4b-50k.jpg)）；[DevLog](../DevLog/2026-11-27-capacity-e4b-coarse-separation.md) |
| **E5** `extract-parallel` | `SceneExtractor` 可选视图剔除 + `RenderableManager` 准备段并行/无 Hierarchy 快径（排序串行保序）+ 编辑器/lemon-game 传 view + 单测（剔除=不写包/并行=串行逐位同） | 1 日 | **✅ 2026-11-27**：50k `scene` **6.14ms**（600 帧 5.36；目标 <6 长跑贴边）；总帧 15.41ms/65fps；静态 11.18ms/89fps；并行=串行逐位同/提炼视图包等价单测；quick 回归 9/9 + smoke-light/fx；[截图](../Baselines/2026-11-27-capacity-e5-50k-game.jpg) · [DevLog](../DevLog/2026-11-27-capacity-e5-extract-parallel.md) |
| **收口** | 50k 收敛 1800 帧复测 ≤16.7ms；静态不回退；20 波 smoke；回归 full；文档/08 §3 登记 | 0.5 日 | **✅ 收批 2026-11-27**：50k **15.41ms/65fps**；静态 **11.18ms/89fps**；20 波 smoke ✅；quick **9/9** + smoke-light/fx ✅；08 §3 ✅；full **44/47**（ctest/smoke-assets 隔离复跑绿；nsi = makensis 3.13 环境）；[收批 DevLog](../DevLog/2026-11-27-s5-closeout.md) |

## 2. 硬约束

- `vtable 61` 不新增槽；组件 id 36→37、系统 21→22（script-tests 布局/计数同步）。
- 无 `SwarmAgent` 的既有场景/金档**零行为/零哈希变化**（default-off）。
- 新系统并行写按固定 chunk 序归并；近战聚合到玩家 Health 的归约序确定（无 RNG）。
- `RenderableManager` 并行只在准备段（per-slot 独立写）；Create/Destroy/排序/分桶串行。
- 单批 ≤2k 行/≤3 天；每批独立绿点。

## 3. 风险与回退

| 风险 | 缓解 |
|---|---|
| 粗分离视觉塌/过散 | 粗格 64/128 两档截图对照；强度/densityCap 场景侧调；不达标回退 boids |
| 并行提取破坏帧序/像素 | 准备段只读 registry + 写 per-slot 临时数组；排序/包序串行；smoke 像素断言 |
| 组件 +1 波及 SDK/编辑器/测试 | LayoutTables/Components/ComponentCatalog/script-tests 一次同步；尾加 id 37 |
| 正常 20 波行为漂移 | Swarm 复刻 MobDrive 语义（速度/26px/5 伤 60 帧/clip 切换）；smoke 计数对拍；保留 C# A/B env |
| 50k 仍不达 60fps | 若三批后 >16.7ms，按剩余段再议（GPU LOD/C# 批并行另立 ADR） |

## 4. 复现/测量命令

```bash
# 50k 收敛（G1）
LEMON_NO_ACTIVATE=1 LEMON_COMBAT_ACTIVE=50000 \
  ./build/mac/Editor/lemon-editor --project demo/combat-test \
  --scene "$PWD/demo/combat-test/Scenes/CombatL.scene" --bench-scene --frames 1800
# 50k 静态（G2）
LEMON_NO_ACTIVATE=1 LEMON_COMBAT_ACTIVE=50000 LEMON_COMBAT_FREEZE=1 \
  ./build/mac/Editor/lemon-editor --project demo/combat-test \
  --scene "$PWD/demo/combat-test/Scenes/CombatL.scene" --bench-scene --frames 1800
# 正常 20 波（G3）
LEMON_NO_ACTIVATE=1 ./build/mac/Editor/lemon-editor --project demo/combat-test \
  --scene "$PWD/demo/combat-test/Scenes/Combat.scene" --smoke --play --frames 600 --no-reopen
```

## 5. 待用户

- [x] **D1–D7 追认**（2026-11-27 用户整批按 ADR 推荐列追认）。
- [x] 开工令：E4a ✅ → E4b ✅ → **E5 ✅** → **收批 ✅（机器面 2026-11-27）**。
- [x] full 回归 + 红点归因（44/47；ctest/smoke-assets 隔离复跑绿；nsi = makensis 环境）。
- [ ] 真人观感复核（50k 堆叠/正常 20 波）= 用户窗口。
