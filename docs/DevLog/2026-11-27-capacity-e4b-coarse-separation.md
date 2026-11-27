# 2026-11-27 — 50k 容量 E4b：粗格密度分离 LOD

Status: **机器面 done（2026-11-27）**——50k 收敛 `Separation` **19.542 → 2.895ms**
（目标 <4ms）；总帧 **36.30 → 19.21ms / 28 → 52fps**；正常 20 波 `ai=swarm` smoke
OK；金回放三档 PASS。下一批 E5（渲染提取）。设计：
[ADR-025](../ADR/ADR-025-Entity-Capacity-LOD.md)（D2）·
[S5 批文件](../Plans/M9/2026-11-27-s5-capacity-e4e5-design.md)。

## 1. 实现（ADR-025 D2）

`SeparationSystem` 内分流：`SwarmAgent` 池非空且单队/soft-collide 队时走粗格路径，
现有 boids 段跳过这些实体；其余场景（无 `SwarmAgent`）逐位不变。

| 步 | 内容 |
|---|---|
| 串行扫描 | 包围盒 + 队一致性（v1 单群；多队混场 / 非 soft-collide 队 → 返回 false 回退 boids，跨队语义不漂）；非有限坐标剔除 |
| 粗格 | 默认 64px；世界跨度过大时放大格边长，单轴 ≤512 格（约 3MB 上限）；`coarse_` 成员复用 |
| 统计 | 串行一遍 count/位置和（池序 = 固定浮点累加序；与线程档无关） |
| 施力 | 并行 grain 256：每代理 3×3 格，质心方向 × 距离衰减 × count；自身格扣除自己；质心与自身近乎重合时力按 d/soft 收敛（防抖动放大）；总力按 `min(nEff, maxNeighbors)` 截断（与 boids 密度上限同语义）；只写自身 Velocity |

确定性：统计串行 + 固定格序；施力逐实体独立 → 线程档无关。粗分离不读空间哈希，
首帧即生效（boids 读上一帧哈希）。新增单测 `TestSwarmSeparationCoarse`：外推/对称/
中心平衡/远格零力/重跑逐位同/多队回退 boids 不互推。

## 2. 实测（50k 活跃收敛，CombatL，1800 帧）

| 指标 | E4a（boids 分离） | E4b（粗格） |
|---|---|---|
| avg / fps | 36.30ms / 28fps | **19.21ms / 52fps** |
| Separation | 19.542ms | **2.895ms**（max 35.1 首帧） |
| SpatialHashRebuild | 1.594 | 1.556 |
| Swarm | 0.722 | 0.690 |
| Animator | 1.118 | 1.030 |
| Movement | 0.302 | 0.284 |
| CSharpBatch | 0.096 | 0.066 |
| scene（E5 目标） | 9.97 | 9.73 |
| 尖刺帧 >25ms | 1354 | **10** |

600 帧短跑复测：17.39ms / 58fps（scene 7.94），尖刺 0。剩余缺口 ≈ 2.5ms，E5
（scene <6ms）为 60fps 主菜。

## 3. 视觉与行为

- 50k 截图（CombatL 收敛，`docs/Baselines/2026-11-27-capacity-e4b-50k.jpg`）：怪海
  铺满视口，未塌成一点；绿色地面缝隙可见，堆叠紧度可接受（ADR-025 D2 口径）。
- 正常 20 波 smoke（`ai=swarm`）：`kills=9991 nativeKills=9991 hits=20282
  swordHits=18536 swords=1320 orbCasts=1 orbHits=1746 flashes=2847 => OK` +
  `editor-smoke PASS`。与 E4a 计数（kills=9994 / hits=20252 / swordHits=18669 /
  swords=1440 / orbHits=1583）的差异 = 分离位置变化改变了剑/火球目标选择，
  属预期玩法面漂移；门禁（近全灭 + 命中 >0 + Play roundtrip）仍绿。

## 4. 门禁

- engine-tests **36,077** checks OK（+6 粗分离单测）。
- script-tests **2,151** checks OK（布局 38 comps / 166 fields 不变）。
- 正常 20 波 smoke + `editor-smoke PASS`。
- 金回放三档 **PASS**：`m7b-p1-sim-st` / `m7b-p1-sim-mt` / `m8b1-script` 全部
  `mismatches=0`（无 `SwarmAgent` 场景 `SwarmSeparate` 恒 false，boids 逐位不变）。
- vtable **61** 不变；组件 37 / 系统 22 不变。

## 5. 下一步

E5：`SceneExtractor` 视口早剔 + `RenderableManager` 准备段并行（scene 9.7 → <6ms），
随后 50k 收敛复测 ≤16.7ms。粗分离参数（格 64px / 衰减 2×格 / soft=radius/2）暂定，
真人走查若观感偏紧再调。
