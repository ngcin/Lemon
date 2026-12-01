# 2026-12-01 — M9 S6 追加：编队代理（squad）模式建成 + 与逐单位模式 A/B + P0 观感

Status: **机器面 done（2026-12-01）**——`demo/battle-test` 新增 squad 模式（600 编队 × 100 视觉兵，逻辑按编队结算）。**同机同二进制 A/B：逐单位 111.7ms/9fps（sim 87.0）→ squad 20.6ms/49fps（sim 6.5，−92.5%）**；`lemon-game` 单视口 **66.1fps**。`Engine/`、`demo/svr-test/`、`Templates/` 零 diff；单元模式回放裁决行逐位不变。**未提交**。

## 1. 做了什么

- **squad 模式**（`Scenes/BattleSquad.scene` + `SquadBattle` / `SquadFx`）：每边 300 队 × 100 名成员（视觉仍 6 万）；成员只有 Transform2D / SpriteRenderer / Animator2D / Hierarchy（**无 Meta / Health / Velocity / Shooter**，不进命中候选、分离、AI）；编队根扛 Meta + Health，齐射 / 索敌 / 阵亡 / 补充按队结算。
- **生成器**：`Prefabs/SquadRed.prefab` / `SquadBlue.prefab`（1 根 + 100 成员子树，队伍色烘进 SpriteRenderer，Animator2D.clipId 运行时代理补写）+ `BattleSquad.scene` + 两个 AssetIds 常量；重跑逐字节一致，既有 111 个资产零变化。
- **bench**：`bench.sh` 增 `BSK_SCENE`（默认 `Scenes/BattleSkills.scene`）；`BSK_SCENE=Scenes/BattleSquad.scene demo/battle-test/tools/bench.sh editor …`。
- **P0 观感**（用户 12-01 反馈"不移动 / 方阵 / 补空生硬"）：
  - 开局两军从中线后 200px 以 90px/s 向中线推进（~2.2s 接敌），根移动、成员层级跟随；
  - 队根低频摆动（±2.5/4px）+ 前排向敌推挤（≤8px）+ 整队 ±0.06rad 摆动；
  - 3 种有机阵型模板（散兵 / 砖缝 / 楔形）+ 成员位置抖动，破掉 10×10 方格；
  - 成员动画相位（`Animator2D.Time` 随机 0–0.4s）与速度（0.9–1.1×）去同步；
  - 成员显形数 ∝ 队 HP（渐进伤亡），阵亡/补员按 6 个/帧渐进显形，不再整队瞬移消失/瞬满；
  - 齐射目标只在前 3 列（54 队）里取最近，避免 300 发齐射把 18 个前排队一次点名打死；重生延迟 90→45 帧。
- **裁决行**新增 `mode=squad` 口径与 `visible / visibleMin`（实际显形成员数，防"降维 = 负载没发生"）。

## 2. 实测（i5-9400F / 编辑器双视口 / 1800 帧 = 预热 240 + 测量 1560；同机同二进制）

| 配置 | 帧均 | fps | sim | Hitbox | Separation | AI | Hash | Animator | CSharp |
|---|---|---|---|---|---|---|---|---|---|
| 单元模式 · typical 2s | 111.7ms | 9 | 87.0 | 54.3 | 16.0 | 8.9 | 3.1 | 1.7 | 0.7 |
| squad · typical 2s（P0 前） | 21.5ms | 46 | 6.4 | 1.48 | 0.95 | 0.007 | 1.49 | 1.08 | 1.23 |
| squad · typical 2s（P0 + 推进 + 目标分散） | **20.6ms** | **49** | **6.5** | 1.14 | 0.89 | 0.007 | 1.51 | 1.16 | 1.64 |

- `lemon-game` 单视口：squad **66.1fps**（P0 前 63.1；单元模式 2026-11-30 记录 10.6fps）。
- squad 裁决（1800 帧，editor 与 game 逐位相同）：`squads=277,289 squadsMin=264,266 membersMin=26400,26600 visible=37573 visibleMin=37146 volleysPerSec=282.3 zoneHitsPerSec=695.4 deathsPerSec=52.0 => WORKLOAD OK`；屏内占比 1.00。
- **降维收益确认**：sim −92.5%（87.0→6.5），其中 Hitbox −98%、Separation −94%、AI ≈0；剩下的 sim 大头是哈希重建 1.5 + CSharpBatch 1.6 + Animator 1.2。
- **下一个墙**：渲染提取段 8.5–9.6ms（6 万视觉兵 + 层级世界变换）——比 sim 还大；要再往下走是 S6 分析里的 D 组（提取并行 / 静态-动态实例分离）。

## 3. 口径与遗留

- **可见密度**：成员数 ∝ 队 HP，稳态实际显形 3.7–4.3 万（约 62–72%），不是恒 6 万；裁决行同时给 `members`（队×100）与 `visible`。这是"渐进伤亡"的代价，也是有意为之（不再整队瞬移）。
- **squad 模式没有弹道曳光**：齐射是脚本结算，没有物理子弹（这正是省下来的大头）；观感上只有技能投射物。若要与单元模式逐帧观感对齐，需要补一层纯表现曳光（池化，成本可忽略）。
- **推进/摆动会改变命中几何**：P0 前后 squad 裁决行不逐位相同（摆根让区域/弹体的命中分布变了）；单元模式未动（回放裁决行仍 144,383.8 / 131,571.2 / 9,566.2）。
- **记录对账**：`2026-11-30` DevLog §2 表里 typical 2s = 146,372 是 `BattleFx` 表现/玩法随机流分开**之前**的 R2 旧数；当前源码稳定复现 **144,383.8**（12-01 三次一致，且与 §3.3 闪红 A/B 同轨迹一致）。旧表已加注。
- **未跑**：squad 的 1 秒射速 / extreme / FX=0 / 多种子；P1 混合前线（接触带 1–2k 真单位）未做；生成器/场景在编辑器打开后的哈希复验（子智能体已验，主会话未重跑）。

## 4. 复现

```bash
cd <Lemon 根>
LEMON_NO_ACTIVATE=1 ./build/mac/Editor/lemon-editor --project "$PWD/demo/battle-test" --frames 60   # 编译/导入
# 单元模式（对照）
demo/battle-test/tools/bench.sh editor unit-typical LEMON_BSK_SKILLS=typical LEMON_BSK_FLASH=list LEMON_BSK_FX=1 LEMON_BSK_FIRE=2
# squad 模式
BSK_SCENE=Scenes/BattleSquad.scene demo/battle-test/tools/bench.sh editor squad-typical LEMON_BSK_SKILLS=typical LEMON_BSK_FLASH=list LEMON_BSK_FX=1 LEMON_BSK_FIRE=2
BSK_SCENE=Scenes/BattleSquad.scene demo/battle-test/tools/bench.sh game   squad-typical LEMON_BSK_SKILLS=typical LEMON_BSK_FLASH=list LEMON_BSK_FX=1 LEMON_BSK_FIRE=2
```

开关：`SQUAD_MEMBERS`（默认 100）· `SQUAD_HP`（默认 90）· 其余 `LEMON_BSK_*` 与单元模式一致。
