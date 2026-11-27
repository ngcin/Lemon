# M9 段后支持批 S3 —— 50k 活跃实体容量测量（引擎改动前置）

Status: **测量 done（2026-11-27）**；引擎改动 = 待用户拍板（**本批引擎零 diff**，只改
`demo/combat-test` 数据面）。目标口径（用户 2026-11-27 拍板）：
**50,000 活跃实体 + 视口子集，稳定 60fps**；流程 = 先测量，再定引擎改动。

> 载体 = [`demo/combat-test`](../../../demo/combat-test/README.md)（M9 q2 战斗验证 Demo，
> 数据-only）。测量环境 = macOS / MoltenVK / AMD RX 590，`CombatL.scene`（256×256 格 =
> 4096×4096px），编辑器 `--bench-scene`（off-screen，Immediate）+ `lemon-game` 真窗口对照。

## 1. 测量载体（demo 数据-only）

| 环境变量 | 作用 |
|---|---|
| `LEMON_COMBAT_ACTIVE=N` | 容量模式：`CombatL` 地图中心 240×240 格（3840px）均匀刷 N 只（250/帧 × 200 帧）；无波次/无技能/玩家站桩（1e9 HP）；视口 2560×1440 初始覆盖约 1/4 |
| `LEMON_COMBAT_FREEZE=1` | 静态 A/B：怪物不挂 `Velocity` + 跳过 `MobDrive`/`MobSprite` + 关分离 → 只留 Animator / SpatialHash / 渲染提取 |
| `LEMON_COMBAT_FX_PER_FRAME` | 飘字预算（容量测量默认 16，可 0 关） |

新增代码只在 `CombatDirector`（`BenchActive`/`FreezeMobs`/`PickSpawnBench`/bench 刷怪分支）、
`MobSystems`（`FreezeMobs` 早退）、`PlayerBrain`（bench 大 HP）三处；正常 20 波路径零行为变化。

## 2. 实测（2026-11-27，本机）

| 场景 | 帧窗 | avg | fps | sim | CSharpBatch | Separation | ScriptEventDispatch | SpatialHash | Animator | scene |
|---|---|---|---|---|---|---|---|---|---|---|
| **50k 静态铺开**（FREEZE） | 1,800 | **16.73ms** | **60** | 6.45 | 3.20 | 0.20 | 0.001 | 1.84 | 1.03 | 7.60 |
| **50k 活跃收敛**（无 FREEZE） | 1,800 | **40.73ms** | **25** | 28.00 | 5.46 | **19.24** | 0.059 | 1.64 | 1.13 | 9.97 |
| 50k 活跃启动窗 | 600 | 51.20ms | 20 | 38.62 | 14.00 | 11.95 | **7.97** | 2.84 | 1.03 | 9.56 |
| `lemon-game` 50k 活跃 | 1,800 | — | **18.1** | — | — | — | — | — | — | — |

补充证据：

- 静态铺开 1,800 帧的 `sim=6.45ms` 是**引擎固定成本**（批量 gather 3.2 + 空间哈希 1.8 +
  动画 1.0 + 分离 0.2）；`scene=7.60ms` 是渲染提取/提交。60fps 只剩 **0.8ms** 余量；
  且仍有 8 个 >25ms 尖刺（CSharpBatch max 34.8 / SpatialHash max 6.7 / pump 14.2），
  **“稳定 60fps”还要同时削尖刺**（见 §4 E1/E3）。
- 活跃收敛 1,800 帧的 `meleePeak=49,719`（最终 50k 几乎全部进入玩家 26px 近战圈）；
  `Separation` 从 0.2ms 涨到 **19.24ms**（max 73.7ms），是 50k@60 的第一瓶颈。
- 启动窗 600 帧的 `ScriptEventDispatch=7.97ms` 由 **72,874 个 `AnimFinished` 事件**造成
  （f=480 时计数；demo 未订阅该事件）——属于「无订阅事件仍逐事件跨桥」的确定性浪费。
- 静态/活跃的 `scene` 差 = 收敛后可见实例增多；`lemon-game` 18.1fps（Quality 降 Low）
  与编辑器 25fps 的差异来自真窗口 2560×1440 + FX/质量链；**用户可见口径以 18fps 为准**。

## 3. 结论

1. **50k 静态铺开已经贴着 60fps 下沿**（16.73ms，余量 0.8ms）；固定成本里
   `scene 7.6 + CSharpBatch 3.2 + SpatialHash 1.8 + Animator 1.0` 必须先降，否则
   活跃增量再优化也没有 60fps 空间。
2. **活跃收敛的 24ms 增量**主要来自 `Separation 19.2`（+19ms）、`CSharpBatch 5.5`（+2.3ms）
   和 `scene 10.0`（+2.4ms）；`ScriptEventDispatch` 稳态只有 0.059ms，启动窗 8ms 是
   AnimFinished 一次性洪水。
3. 以当前引擎能力，**50k 活跃 + 收敛怪海 @60fps 不是一次小优化能达成的**；需要分阶段
   容量批（先低风险固定成本，再 ADR 级 AI/渲染）。如果口径放宽为「50k 活跃但空间铺开、
   不全部收敛到视口」，静态 60fps 已经接近达成，差距在活跃增量 2–5ms。

## 4. 引擎候选（待拍板，按风险/收益排序）

| # | 候选 | 预估收益（50k 收敛） | 风险/成本 | 备注 |
|---|---|---|---|---|
| E1 | **事件订阅掩码**：C++ 侧按订阅类型过滤后再进 C# 派发（`AnimFinished` 无订阅 → 0 跨桥） | 启动窗 -8ms；稳态小 | 低（ScriptHost/Events/Animator；可加默认全开回退） | 72,874 事件实证 |
| E2 | **Separation 扫描预算/粗 LOD** + `maxNeighbors==0` 真早退 | -13~-15ms（19.2 → 4~6） | 中（确定性顺序 + 视觉力近似；需 03/ADR 注记） | 当前 `0` 仍查询 6.8ms（文档称“关闭”） |
| E3 | **SDK `Query.With<4..8>`**（C++ 已支持 8，C# 只到 3）→ MobDrive+MobSprite 单遍 | -1.5~-2.5ms（CSharpBatch 5.5 → ~3.5） | 低（SDK + script-tests） | 同时省一次 gather |
| E4 | **原生 AI LOD / Swarm**：Chase/新组件在 C++ 并行驱动位移+近战，C# 只留轻量动画/flip | CSharpBatch 5.5 → <1ms；Separation 可同步 LOD | **高（ADR 级；回放确定性）** | 50k@60 收敛场景的必要项 |
| E5 | **渲染提取早剔/LOD**：`SceneExtractor` 按视口跳过 `SetAll`，packet 分桶优化 | scene 7.6~10 → 5~6ms | 中（需要把 view 传进提取器；收敛怪海全在屏时收益有限） | 与视口子集口径强相关 |
| E6 | SpatialHash/Animator 并行/分块 | -1~2ms | 中低 | 非第一瓶颈 |

**推荐顺序**：先 E1 + E2 + E3（低/中风险，可独立验收，不触 ADR）→ 重测 50k；
若仍不到 60fps，再开 E4（ADR）+ E5 的容量批。E1/E2/E3 的验收门 = 50k 收敛帧窗
`Separation <8ms`、`ScriptEventDispatch <1ms`、`CSharpBatch <4ms`，且正常 20 波 bench
与金回放零回归。

## 5. 复现命令

```bash
# 50k 静态铺开（引擎 floor）
LEMON_NO_ACTIVATE=1 LEMON_COMBAT_ACTIVE=50000 LEMON_COMBAT_FREEZE=1 \
  ./build/mac/Editor/lemon-editor --project demo/combat-test \
  --scene "$PWD/demo/combat-test/Scenes/CombatL.scene" --bench-scene --frames 1800

# 50k 活跃收敛（AI 全开）
LEMON_NO_ACTIVATE=1 LEMON_COMBAT_ACTIVE=50000 \
  ./build/mac/Editor/lemon-editor --project demo/combat-test \
  --scene "$PWD/demo/combat-test/Scenes/CombatL.scene" --bench-scene --frames 1800

# 真窗口（用户可见 fps）
LEMON_NO_ACTIVATE=1 LEMON_COMBAT_ACTIVE=50000 \
  ./build/mac/Engine/Entry/lemon-game --project demo/combat-test \
  --frames 1800 --screenshot /tmp/combat-50k.png
```

## 6. 验收（本批）

- [x] 50k 刷满（`[combat] bench … spawned=50000`；alive=50002）；静态/活跃 A/B 可复现。
- [x] 正常 20 波路径零行为变化（`--smoke --play --frames 600` `=> OK` + `editor-smoke PASS`）。
- [x] 引擎零 diff（`Engine/` 无改动）；本批只改 demo 数据面 + 文档。
- [ ] **待用户拍板**：引擎改动范围（E1+E2+E3 先做 / 直接全量 E1–E5 / 仅登记）。
> **后续（2026-11-27 同日）**：用户拍板 E1+E2+E3 → [S4 引擎批](./2026-11-27-s4-capacity-e1e3.md)
> 已收口（E1/E3 达成；E2 scanBudget 实测对 50k 收敛无效，目标未达成；E4/E5 待拍板）。
