# 2026-11-27 — 50k 活跃实体容量测量（引擎改动前置）

> 50k 实体容量测量（引擎改动前置）

Status: 测量 done（2026-11-27）；引擎改动 = 待用户拍板。工程
[`demo/combat-test`](../../demo/combat-test/README.md)。**本批引擎零 diff**（只改 demo
数据面 + 文档）。批文件：[`Plans/M9/2026-11-27-s3-entity-capacity-measure.md`](../Plans/M9/2026-11-27-s3-entity-capacity-measure.md)。
> **后续（2026-11-27 同日）**：用户拍板先做 E1+E2+E3，已在
> [S4 引擎批](../Plans/M9/2026-11-27-s4-capacity-e1e3.md) /
> [DevLog](./2026-11-27-capacity-e1e3-engine.md) 收口（E1/E3 达成，E2 scanBudget
> 对 50k 收敛无效；E4/E5 待拍板）。

## 1. 起点

用户 2026-11-27 拍板：目标口径 = **50k 活跃实体 + 视口子集，稳定 60fps**；流程 =
先做测量批，再定引擎改动。此前 combat-test 的 20 波（10k/波、总 200k）优化后
12,500 帧平均 6.3–6.5ms/153–160fps，但那不是“50k 同时活跃”的稳态。

## 2. 测量载体

`demo/combat-test` 增加两个数据面开关（正常 20 波路径零行为变化）：

- `LEMON_COMBAT_ACTIVE=N`：`CombatL`（4096×4096）中心 240×240 格（3840px）均匀刷 N 只
  （250/帧 × 200 帧）；无波次/技能；玩家站桩（1e9 HP）；视口 2560×1440 初始约覆盖 1/4。
- `LEMON_COMBAT_FREEZE=1`：静态 A/B——怪物不挂 `Velocity`、跳过 `MobDrive`/`MobSprite`、
  关分离；只留 Animator / SpatialHash / 渲染提取。
- 新增 `PickSpawnBench`、`MobDrive/MobSprite` 的 `FreezeMobs` 早退、`PlayerBrain` bench HP。

## 3. 数据（本机 macOS / MoltenVK / RX 590）

| 场景 | 帧窗 | avg | fps | sim | CSharpBatch | Separation | ScriptEventDispatch | SpatialHash | Animator | scene |
|---|---|---|---|---|---|---|---|---|---|---|
| **50k 静态铺开** | 1,800 | **16.73ms** | **60** | 6.45 | 3.20 | 0.20 | 0.001 | 1.84 | 1.03 | 7.60 |
| **50k 活跃收敛** | 1,800 | **40.73ms** | **25** | 28.00 | 5.46 | **19.24** | 0.059 | 1.64 | 1.13 | 9.97 |
| 50k 活跃启动窗 | 600 | 51.20ms | 20 | 38.62 | 14.00 | 11.95 | **7.97** | 2.84 | 1.03 | 9.56 |
| `lemon-game` 50k 活跃 | 1,800 | — | **18.1** | — | — | — | — | — | — | — |

关键证据：

- 静态铺开是**引擎 floor**：16.73ms 已贴 60fps 下沿（余量 0.8ms），但仍有 8 个 >25ms
  尖刺（CSharpBatch max 34.8 / SpatialHash max 6.7 / pump 14.2）——「稳定」还要削尖刺。
  `CSharpBatch 3.2`（其中 gather ~3.2ms，AI 早退）、`scene 7.6`、`SpatialHash 1.8`、
  `Animator 1.0` 是固定成本。
- 活跃收敛的增量约 **24ms**：`Separation 19.2`（max 73.7）、`CSharpBatch 5.5`、
  `scene 10.0`（可见实例增多）。最终 `meleePeak=49,719`（50k 几乎全部进入 26px 近战圈）。
- 启动窗的 `ScriptEventDispatch 7.97ms` 来自 **72,874 个 `AnimFinished`**（f=480 计数）；
  demo 未订阅 AnimFinished——无订阅事件仍逐事件跨桥。
- `lemon-game` 18.1fps（Quality 降 Low，EMA 47ms）是用户可见口径；编辑器 bench 25fps
  的差异来自真窗口 2560×1440 + FX/质量链。

## 4. 结论与候选

- 50k 静态铺开 ≈ 60fps；50k 活跃收敛 ≈ 25fps（游戏 18fps）。想达 60fps，必须同时削
  **固定成本**（scene/batch/spatial/animator）与**活跃增量**（separation/batch/scene），
  不是单点优化。
- 候选（按风险/收益）：
  1. **E1 事件订阅掩码**：无订阅类型不进 C# 派发；启动窗 -8ms，低风险。
  2. **E2 Separation 扫描预算/粗 LOD + `maxNeighbors==0` 真早退**：19.2 → 4~6ms；中风险。
  3. **E3 SDK `Query.With<4..8>`**（C++ 已支持 8，C# 只到 3）：MobDrive+MobSprite 单遍；
     -1.5~2.5ms；低风险。
  4. **E4 原生 AI LOD/Swarm**（ADR 级）：CSharpBatch <1ms；50k 收敛 60fps 的必要项。
  5. **E5 渲染提取早剔/LOD**：scene 7.6~10 → 5~6ms；收敛怪海全在屏时收益有限。
- 推荐先做 **E1+E2+E3**（不改 ADR，可独立验收），重测 50k 再决定 E4/E5。

## 5. 复现命令

见批文件 §5；核心三条：

```bash
LEMON_NO_ACTIVATE=1 LEMON_COMBAT_ACTIVE=50000 LEMON_COMBAT_FREEZE=1 \
  ./build/mac/Editor/lemon-editor --project demo/combat-test \
  --scene "$PWD/demo/combat-test/Scenes/CombatL.scene" --bench-scene --frames 1800
LEMON_NO_ACTIVATE=1 LEMON_COMBAT_ACTIVE=50000 \
  ./build/mac/Editor/lemon-editor --project demo/combat-test \
  --scene "$PWD/demo/combat-test/Scenes/CombatL.scene" --bench-scene --frames 1800
LEMON_NO_ACTIVATE=1 LEMON_COMBAT_ACTIVE=50000 \
  ./build/mac/Engine/Entry/lemon-game --project demo/combat-test \
  --frames 1800 --screenshot /tmp/combat-50k.png
```

## 6. 验证面

- 50k 刷满：`[combat] bench … active=50000 spawned=50000 … => OK`；`alive=50002`。
- 正常 20 波：`--smoke --play --frames 600` 仍 `=> OK` + `editor-smoke PASS`（rc=0，
  `[combat] ready … bench=0 freeze=0` 回显容量模式默认关）。
- 引擎零 diff；本批只改 `demo/combat-test/Assets/Scripts/{CombatDirector,MobSystems,PlayerBrain}.cs`
  与 README/批文件/本 DevLog。

## 7. 待用户

引擎改动范围三选一：

- **A（推荐）**：先做 E1+E2+E3 低/中风险批（事件掩码 + 分离预算/早退 + SDK 4 组件查询），
  重测 50k；目标把收敛窗 `Separation <8ms`、`ScriptEventDispatch <1ms`、`CSharpBatch <4ms`。
- **B**：直接立项完整 50k@60 容量段（E1–E5，含 E4 ADR + E5 渲染提取），多批次推进。
- **C**：只登记本测量与候选，暂不动引擎（先做 M7b ⑨/走查窗口）。
