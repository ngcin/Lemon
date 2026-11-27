# 2026-11-27 — combat-test 性能批：怪物批量驱动 + 伤害飘字

Status: 机器面 done（2026-11-27）；真人走查 = 用户窗口。工程
[`demo/combat-test`](../../demo/combat-test/README.md)。**数据-only，引擎零改动**。

## 1. 需求与实报

用户走查两条：

1. **中间怪物一出来，FPS 就迅速降低**——需要排查和优化。
2. **没有伤害飘字**——需要加上，并观察性能。

复现环境：macOS / MoltenVK / AMD RX 590，`Combat.scene`（S 档 64×64），
autopilot 默认开，20 波 × 10000 只 / 10s。

基线（改动前，本机 `--bench-scene`，off-screen）：

| 帧窗 | avg | CSharpBatch avg/max | Separation avg/max | DestroyCommit avg/max | >25ms 尖刺 | frameMax |
|---|---|---|---|---|---|---|
| 3,400 帧（≈5 波） | 9.66ms / 103fps | 2.076 / 34.054ms | 1.005 / 25.603ms | 0.749 / 37.589ms | 18 | 52.13ms |
| 12,500 帧（20 波） | 9.30ms / 107fps | 2.122 / 41.017ms | 1.024 / 47.207ms | 0.746 / 65.177ms | 87 | 73.06ms |

`lemon-game --frames 3600`：**76.4fps**，过程中两次 `quality downgrade -> Med/Low`
（EMA 42.0 / 55.7ms）——用户观感即这些 >16.7ms 的帧把 FIFO 60Hz 打到 30fps。

## 2. 根因

1. **每只怪一个 `MobBrain`（LemonBehaviour）**：`Update` 每帧做 4~6 次
   `GetComponent` / `SetComponent` / `Anim.Play`，全部经 C#↔C++ 桥。10k~200k 只怪把
   `CSharpBatch` 推到 avg 2ms / max 41ms；`DestroyCommit` 还要为每只怪走 C# `OnDestroy`
   通知（max 65ms）。引擎 04 §3 的纪律是**热路径用 Chunk span**（`IForEachSystem`），
   逐怪脚本只适合低频对象。
2. **分离力默认 `maxNeighbors=10`**：万人同屏时每帧每怪最多 10 次邻居查询，
   `Separation` max 47ms。
3. **死亡由 MobBrain 逐怪计时**，销毁提交时集中触发 C# Detach；死亡波峰与 500 剑齐射叠加。
4. **飘字其实在渲染，但看不见**：1/8 抽样、字号 1.0、颜色偏蓝、位置在怪身体中间；
   截图里只有很小一片蓝字。

## 3. 改动（全部在 demo 脚本域）

| 文件 | 改动 |
|---|---|
| `Assets/Scripts/MobSystems.cs`（新增） | `MobDriveSystem`：`IForEachSystem`，Query = `Transform2D + Velocity + Animator2D`；按 Animator2D.ClipId ∈ 怪物 clip 集识别（玩家 P 系 / 火球 OrbClip / 特效 ImpactClip 自然跳过）；追击/停步、动画段切换（直写 span，不调 `Anim.Play`）、近战伤害按“每只怪每 60 帧 5 伤”逐帧折算累计、顺手把活怪装入 `SwordGrid`。`MobSpriteSystem`（`Transform2D + SpriteRenderer + Animator2D`）：按玩家相对 X 写 flipX。 |
| `Assets/Scripts/CombatDirector.cs` | 退役 `AttachScript(MobBrain)`；新增死亡动画队列 `s_deaths`（30±id 帧 → 销毁预算队列）、近战伤害逐帧一次结算、飘字预算（默认 16/帧，`LEMON_COMBAT_FX_PER_FRAME` 可调）+ `PopDamage`（`FxStyle.Pop`，暖黄 30 / 橙 15 / 白近战 / 红玩家）+ 伤害标签静态表（常见值零分配）；`OnNativeDeath` 登记死亡表现；`OnNativeHit` 1/4 抽样在**任何原生组件调用前**早退；BURST 日志只在有击杀/命中帧打印（此前每波 200 行 `spawn=50`）。 |
| `Assets/Scripts/SwordSystems.cs` | 删除 `MobGridSystem`（并入 MobDrive）；`SwordGrid.MaxMobs` 2 万 → 21 万（覆盖 20 波累计）；剑目标 `Pick` 保持全候选哈希打分（48 候选预算版实测导致目标漂移、存活怪堆到 2 万，已回退）；`Begin` 由 `CombatDirector.Update` 保底复位 + 静态构造把空链头填 -1。 |
| `Assets/Scripts/PlayerBrain.cs` | 玩家受击飘字 `-N`：聚合伤害每帧一条、溢出伤害按实际扣血显示（`min(dmg, hp.Cur)`）。 |
| `Assets/Scripts/GameMain.cs` | 注册 `MobDriveSystem` / `MobSpriteSystem`，移除 `MobBrain` 与 `MobGridSystem` 注册。 |
| `Assets/Scripts/CombatConfig.cs` | 新增飘字配色常量（RGBA 序）。 |
| `tools/gen-project.py` + `MobSystems.cs.meta` | 新脚本纳入名字哈希 GUID 表（`7ed3609e2fa1d1e8`）。 |

`MobBrain.cs` 保留作“逐怪脚本”对照实现（不注册、不 Attach）。

## 4. 实测（同一命令，改动后）

`--bench-scene --frames 12500`（两次复跑，6.27~6.53ms）：

| 指标 | 基线 | 改动后 |
|---|---|---|
| avg | 9.30ms / 107fps | **6.3~6.5ms / 153~160fps** |
| CSharpBatch avg / max | 2.122 / 41.017ms | **1.62~1.64 / 29.5~34.7ms** |
| Separation avg / max | 1.024 / 47.207ms | **0.33~0.37 / 24.4~26.2ms** |
| DestroyCommit avg / max | 0.746 / 65.177ms | **0.003 / 0.03~0.04ms** |
| Hitbox avg | 0.347ms | 0.21~0.22ms |
| ScriptEventDispatch avg / max | 0.031 / 20.033ms | 0.027 / 10.0~13.7ms |
| >25ms 尖刺 | 87 | **6~7**（其中一次含 1.4s `pump` 环境停顿，见 §6） |
| frameMax | 73.06ms | **34.23ms**（剔除环境停顿的复跑） |

`lemon-game --frames 3600`（同截图口）：**76.4 → 153~154fps**（两次），全程无 quality downgrade。

伤害飘字：`/tmp/combat-dmg-final.png`（f=360）可见满屏暖黄 "30"、橙色 "15"，
颜色/字号/上浮都清晰；Fx 池 512 + 每帧 16 条预算保证不爆。

## 5. 验证面

- `dotnet build demo/combat-test/Assets/Scripts/Game.csproj -c Release`：0 warning / 0 error。
- `--smoke --play --frames 600`：`[combat] smoke … kills=9995 nativeKills=9995 hits=20199
  swordHits=18687 orbHits=1512 => OK` + `editor-smoke PASS`（rc=0）。
- `lemon-game --frames 360` 截图确认飘字；`--frames 3600` 确认帧率与无降档。
- 飘字预算 A/B：`LEMON_COMBAT_FX_PER_FRAME=0`（关）/`16`（默认）/`128`（密集），
  `[combat] ready … fxPerFrame=N` 回显。
- 引擎零 diff（`git status` 中 `Engine/` 无改动）；新脚本 GUID 走名字哈希，guid-lint 口径不变。

## 6. 剩余观察项

- `CSharpBatch` 仍有 ~30ms 单帧尖峰（波峰/齐射帧），`Separation` ~24ms；来源是
  50 只/帧孵化 + 200k 池扩容期，属于“20 波 × 10000”这一极端设计与机器抖动的叠加。
  继续降需要引擎侧孵化分摊/池预分配，属后续批次。
- 一次 12,500 帧跑出 `pump=1385~1428ms` 的整帧停顿（同轮有并行的 `dotnet build` / 系统活动），
  判环境干扰，不计入上表；复跑已消失。
- 玩家在万人堆中仍会被持续近战打死（演示语义，60 帧复活）；如需长时间演示可再调
  `PlayerBrain` 的 HP 或怪物伤害，本批未动玩法数值。

## 7. 参考

- 工程说明：[`demo/combat-test/README.md`](../../demo/combat-test/README.md)（十七轮）。
- 上一轮（Fire Orbit）：[`2026-11-27-combat-test-orbit-skill.md`](./2026-11-27-combat-test-orbit-skill.md)。
- 引擎批量系统设计：`docs/EngineDesign/04-CSharp-Scripting.md` §3（Chunk span 热路径）。
