# 2026-11-27 — combat-test 新技能：Fire Orbit 环身火球

Status: 机器面 done（2026-11-27）；真人走查 = 用户窗口。工程
[`demo/combat-test`](../../demo/combat-test/README.md)。**数据-only，引擎零改动**。

## 1. 需求与落位

用户要求：在既有战斗 Demo 上新增一个**围绕玩家旋转、攻击周围敌人**的技能（"类似火球"）。

落位：

- **键位 P = Fire Orbit**（R 仍是 Flying Sword；`Esc/P` 共用引擎 bit6，本 Demo 无暂停菜单）。
- 8 颗火球绕玩家 **90px** 半径、**240°/s** 匀速旋转（约 0.67 圈/秒），持续 **8s**、
  CD **10s**；每颗火球独立 `Hazard`，每 **0.25s** 对半径 **16px** 内 team1 造成 **15 伤**。
- autopilot 首卦第 91 帧（与飞剑第 61 帧错开），之后每 600 帧；烟囱帧 480 前两者都已命中。

## 2. 实现（不改引擎）

| 层 | 做法 |
|---|---|
| 生成 | `PlayerBrain.CastOrbit → CombatDirector.SpawnFireOrbit`：8 个 `Instantiate.Spawn`，生成时按 `360°/8` 铺满全周 |
| 运动 | 新增 `OrbitDriveSystem`（`IForEachSystem`，Query = `Transform2D + Meta + Animator2D`）：只对 `team=3` 且 clip = `orb_spin` 的实体，按当前相对角 + `ω·dt` 写回 `Transform2D.Pos`；玩家平移时整圈跟随 |
| 命中 | 原生 `Hazard`（Dps = 15 / 0.25s，Radius = 16，TickPhase 按 index 错开 0.02s）→ SpatialHash + Hit 事件；`team=3` 对 `team=1` hostile |
| 寿命 | 原生 `Projectile.Lifetime = 8s`（Speed = 0 / Damage = 0 / HitRadius = 0），到期由 `ProjectileLifetimeSystem` 回收 |
| 统计 | `CombatDirector.OrbCasts / OrbHits`；`OnNativeHit` 按 `P0`（火球 15 / 飞剑 30）分流 `orbHits/swordHits` |

选择原生 `Hazard` + `Projectile` 的原因与飞剑一致：不引入逐火球脚本/逐帧命中查询，
8 颗火球的追加成本可忽略；动画由 `Animator2D` + 60 帧 clip 播放。

## 3. 素材

- 源：TestDemo `Skills/003 - Mage Skills/Skill Anims/Sprite - Fire Ball.16607ed2e8dccbb8.png`
  （680×54 = 10×6 格 × 68×9，60 帧）。
- 生成器重排为 **1280×288 = 10×6 格 × 128×48**：彗头（源 x≈0..15）对齐大格中心，
  这样 `Transform2D.Pos` = 火球本体位置，**视觉彗头与 Hazard 判定同点**；
  烘焙橙色高斯光晕（半径 34）与白热核心（半径 14），源图 RGB×1.45/1.35/1.2 提亮。
- clip：`orb_spin` 30fps / loop / 60 帧；`OrbScale = 1.55`（约 198×74 世界像素）。
- 许可：TestDemo 工程内无独立许可文件，与 `sword/hit` 同列"**待用户确认**"；
  未确认前不对外分发。`README` 素材表已登记。

## 4. 验证（2026-11-27 实跑）

生成器：`python3 -I demo/combat-test/tools/gen-project.py`（重复运行一致）。
C#：`dotnet build … Game.csproj -c Release` → **0 warning / 0 error**。

S 档烟囱（`--smoke --play --frames 600`）：

```
[combat] f=61 volley swords=500 step=0.7deg
[combat] f=91 fireOrbit orbs=8 r=90 speed=240deg/s life=8s
[combat] smoke tier=S spawned=10000 waves=1 kills=10000 hits=20221
         swordHits=18704 swords=1500 orbCasts=1 orbHits=1512 flashes=2652 => OK
[combat-perf] tier=S gcAllocPerFrame=0B
[lemon] editor-smoke PASS
```

- 新增裁决位：`OrbCasts > 0 && OrbHits > 0`（火球确实生成且命中）。
- 截图：`/tmp/combat-orbit-final.png`（120 帧，飞剑 + 火球同时在场）；
  独立视觉检查时临时关飞剑（`/tmp/combat-orbit-only-final.png`），确认火球环半径/朝向正确。
- 顺手修：飞剑齐射日志 `step={_volleyStepDeg:0.1}` 在 .NET 10 下实际输出 `11`
  （自定义格式串把 `1` 当字面量），改 `:F1` 后输出 `0.7`；README 期望值恢复一致。
- 性能参考：同一 10k 怪配置下 900 帧 `--bench-scene` 本次 `frameAvg=9.10ms / 110fps`
  （与 §20 的 9.35ms/107fps 同量级；8 颗火球非主要成本，未另设门禁）。

## 5. 备注

- 火球在 `Hazard` 命中后不消失、不转向——是"持续环身伤害区"，不是弹道；
  这与 Flying Sword 的追踪逻辑刻意不同。
- 火球穿墙（直写 `Transform2D.Pos`，无 `Velocity`），符合"环身法术"直觉。
- `P` 与暂停共用输入位；若后续 Demo 加暂停菜单，需要另找技能键或做模式分流。
- 改动文件：`demo/combat-test/tools/gen-project.py`、`Assets/Scripts/{CombatConfig,CombatDirector,PlayerBrain,GameMain,OrbitSystems}.cs`、
  `Assets/orb.png` + `.meta`、`Assets/Animations/orb_spin.clip`、`README.md`。
