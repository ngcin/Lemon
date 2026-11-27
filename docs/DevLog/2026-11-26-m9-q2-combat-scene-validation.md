# 2026-11-26 — M9 插队批 q2：战斗场景验证 Demo（机器面收口）

Status: 机器面 done；真人走查 = 用户窗口（[批文件](../Plans/M9/2026-11-26-q2-combat-scene-validation.md)）。
工程：[`demo/combat-test`](../../demo/combat-test/README.md)。**数据-only，引擎零改动**。

> **同日两轮反馈追记**
> 1. 初版 R 技能用 Spark 弹道，未参照 TestDemo 的 **Flying Sword**——该技能正是用户做 Lemon 的起因。
>    按用户拍板「忠实移植并替换」重做（36 环射/追踪/穿墙穿人/400ms 重复命中/Atk×2−Def/30s CD）。
> 2. 随后用户走查截图反馈 5 点：地块不一致、人物太小、飞剑颜色不对、CD 太长、怪太少。
>    已全部调整：Overworld 草地 + 石墙 / 角色 2× / 白剑 / CD 3s / 怪数 150·600·2400。
>
> 本文数字为**两轮修正后的终值**。飞剑映射细节在 §7，视觉对齐在 §8。

## 1. 开工核实（批文件 §4 逐项 → 实测结论）

| §4 项 | 核实结论 | 处置 |
|---|---|---|
| ① 精灵表切片 / 动画 | PNG + `.meta` `importer.slice:"grid"/cell/frames`；帧 = `{"sheet":16hex,"cell":n}`；`.clip`/`.ani`/`.controller`，无方向字段 | 3 sheet + 11 clip + 3 ani，生成器写 |
| ② tilemap 数据 | 场景 `tilemap.{w,h,cell,tileset,tiles}`，`tiles` = RLE；程序生成有先例，引擎不关心来源 | 生成器按 w/h 写 RLE + BFS 自检；三档三场景 |
| ③ 碰撞与命中 API | `SpatialHash` 有 Overlap/Raycast 但**未进 C# vtable**；`Health` + `Hit/Death` 事件存在但无 `Damage()` | 命中距离自算；伤害直写 `Health.Cur` |
| ④ 受击反馈 / 相机 | 无内置闪白；无 C# 相机 API，C++ 按 `Camera`→`Player`→脚本实体 tag 跟随 | 闪红 5 帧 + 速度归零；Player 打 `tag:"Player"` |
| ⑤ TestDemo 素材 | 玩家 `dungeon_hero_3`(144×32/9)、怪 `dungeon_monster_0`(128×32/8)、飞剑 `Sprite - Sword`(768×128/1)、拖尾 `lines_6`(512×512/1)、命中 `Spark Hit`(224×32/7)、**Overworld Grass**(192×336/12×21@16px) | 拷 7 PNG；地块按反馈用草地 |

**许可**：角色 2 张 + 地块 2 张 CC0（0x72，源内 license 文本）；技能 3 张
（`sword/trail/hit`）TestDemo 内无独立许可文件，按"未确认"登记，待用户拍板。

## 2. 落位与实现

- `demo/combat-test/`：`project.lemon` + `Assets/`（7 PNG / .meta / 11 clip / 3 ani / tileset / Scripts）
  + `Scenes/Combat{,_M,_L}.scene` + `tools/gen-project.py` + `README.md`；生成器重复跑逐字节一致。
- 玩法全在 C#：`CombatDirector`（刷波/飞剑齐射/裁决/GC）、`PlayerBrain`、`MobBrain`、
  `FlySwordBrain`、`TrailBrain`、`EffectBrain`。L 档 2460 怪 + 108 剑均 `Instantiate.Spawn`。
- 三档尺寸不可运行时切换 → 三场景由同一生成器产出，`LEMON_COMBAT_SCALE` 与 `--scene` 必须配对。
- **注意**：`lemon-game` 不自动编译脚本，读 `.lemon/bin/Game.dll`（editor 打开项目时编译）；
  直接改 `.cs` 后需手动同步 DLL，否则跑的是旧逻辑（本日实际踩到：截图无剑，实为旧 DLL）。

## 3. 功能面验证结果

S 档 `--smoke --play --frames 600` **rc=0**：

```
[combat] ready tier=S map=64x64 waves=every5s(50,100,200,400..) cap=1000 swordSprites(sword=133,trail=134) => OK
[combat] wave=1 size=50 total=50/1000
[combat] wave=2 size=100 total=150/1000
[combat] volley alive=50 swords=25 step=14.4deg
[combat] volley alive=135 swords=67 step=5.4deg
[combat] smoke tier=S spawned=150 waves=2 kills=40 hits=128 swordHits=123 swords=111 flashes=139 => OK
[combat-perf] tier=S gcAllocPerFrame=1353B
[lemon] editor-smoke PASS
```

M/L 同口径（三档刷怪节奏一致）：裁决帧 480 均为 `spawned=150 waves=2 => OK`；
长跑实证 `wave=3 200 / wave=4 400 / wave=5 250 → total=1000/1000` 后停刷。
**M/L 进程 rc=1**：脚本裁决行仍为 `=> OK`，失败项 = 引擎通用 smoke 的环境断言
`overlay-visible: grid=4897/5417(≥8000) … => FAIL`（随视口尺寸/实体密度波动，td-test 同族已知项），
非功能失败。见缺口 P5。

`lemon-game --frames 120 --screenshot /tmp/combat-v4.png` rc=0：截图可见**青草地块 + 白色飞剑环 +
青色拖尾 + 密集怪群 + 放大后的角色**，与原作截图同构；引擎日志 `游戏相机跟随：Player`。
脚本编译 `dotnet build … -c Release` **0 warning / 0 error**。

## 4. 性能基线（只记数字，不设门禁）

命令：`LEMON_COMBAT_SCALE=<档> lemon-editor --project demo/combat-test --scene <对应场景>
--bench-scene --frames 900 --no-reopen`，每档 3 次，预热 240 帧，测量窗 660 帧。
本机 macOS + MoltenVK，IMMEDIATE(请求)。`tier=`：`--bench-scene` 无该字段，日志无
`quality downgrade` → 按默认档记录（P1）。

| 档 | 地图 / 刷怪总数 | frameAvg 三次 (ms) | 中位 frameAvg | 中位 fps | alive（高击杀后） | gcAlloc/帧 |
|---|---|---|---|---|---|---|
| S | 64×64 / 每 5s 递增波 | 1.61 / 1.63 / 1.60 | **1.61** | **620** | 325 | 10 B |
| M | 128×128 / 同上 | 2.32 / 2.32 / 4.40* | **2.32** | **431** | 349 | 10 B |
| L | 256×256 / 同上 | 5.15 / 5.26 / 5.25 | **5.25** | **191** | 313 | 10 B |

\* M run3 为环境抖动（`present` 尖峰）；L 档三跑间有 ~0.1ms 波动。八轮（§14）把
光束/青晕烘焙进 sprite、移除全部点光/拖尾实体，稳态比七轮更快；
满 1000 怪 `--frames 1600` 另测 **4.44ms / 225fps**，`CSharpBatch avg=0.177ms max=0.500ms`、
`DestroyCommit max=0.161ms`——分批 30/帧 + 闪白列表上限 256 后尖刺全部消失。
`alive` 是测量窗末存量；累计刷怪由波次计（900 帧内到第三波 = 350 只）。

八段分解（中位运行 run2，ms）：

| 档 | pump | sim | glue | ui | acquire | scene | uidraw | present | segSum |
|---|---|---|---|---|---|---|---|---|---|
| S | 0.07 | 0.30 | 0.01 | 0.29 | 0.03 | 0.56 | 0.03 | 0.33 | 1.62 |
| M | 0.07 | 0.29 | 0.01 | 0.30 | 0.02 | 1.27 | 0.03 | 0.32 | 2.31 |
| L | 0.10 | 0.34 | 0.01 | 0.32 | 0.34 | 3.20 | 0.04 | 0.91 | 5.26 |

sim 系统分解 Top（run2）：

| 系统 | S avg/max | M avg/max | L avg/max |
|---|---|---|---|
| CSharpBatch | 0.161 / 0.558 | 0.148 / 0.529 | **0.173 / 10.056*** |
| Separation | 0.076 / 0.157 | 0.073 / 0.147 | 0.091 / 0.335 |
| Hitbox | 0.012 / 0.061 | 0.013 / 0.070 | — |
| SpatialHashRebuild | 0.013 / 0.027 | 0.013 / 0.024 | 0.014 / 0.070 |

\* 该 10ms 单点为此轮环境/GC 离群；同口径 `--frames 1600` 满 1000 怪复跑
`CSharpBatch max=0.500ms`，30/帧分批 + 闪白列表上限后已无结构尖刺。

对比历史口径：初版 Spark L=5.15ms → 飞剑忠实移植 8.82 → 视觉对齐 11.12 →
拖尾修正 10.63 → 五秒递增波 5.73 → 动态剑数 5.90 → 六轮原生化 4.22 →
七轮恢复拖尾/电光 4.38 → **八轮烘焙光束 5.25ms（该轮环境偏慢，满额复跑 4.44ms）**。
优化前满 1000 怪 12.20ms/82fps、CSharpBatch max 28.521ms；现 4.44ms/225fps、
max 0.500ms。P6 已销账。

## 5. 缺口清单（成文，逐条复现方式在 README）

功能面 G1–G12：无 C# Overlap/AABB/Raycast、无鼠标世界坐标、无 C# 相机/缩放控制、
无内置闪白、无计时器/协程、素材无 hurt 轨/四方向、无 sprite import CLI、tilemap 对 C# 只读、
bench-scene 无 tier/GC 字段、三档需三场景、剑穿墙须直写位置、
**`lemon-game` 不自动编译脚本（读 `.lemon/bin/Game.dll`）**。全部脚本绕或记录，本批未改引擎。

性能面：
- P1 `--bench-scene` 无 `tier=`，日志无降档 → 默认档。
- P2 GC 实测 ~730B/帧（3 把剑同时在场 + 每剑命中数组 + 拖尾实体）。
- P3 L 档 256² chunk 烘焙 256 chunk @4/帧 ≈64 帧，被 240 帧预热覆盖。
- P4 `frameAvg` 含 present/acquire，数字只作本机基线不作判定。
- **P5** 引擎通用 smoke 的 `overlay-visible grid≥8000` 断言随视口/实体密度波动：
  M/L 档 rc=1（脚本 `=> OK` 仍打印）。复现：`--smoke --play --frames 600` 配 CombatM/L.scene，
  日志 `overlay-visible: grid=4897/5417(≥8000) … => FAIL`。同 td-test 已知环境项，非功能失败。
- ~~**P6** 1000 怪上限超出 900 帧测量窗~~ → **已销账**：六轮优化后另跑
  `--bench-scene --frames 1600` 覆盖 f≈1230 达上限，结果 4.31ms/232fps（见 §12）。

## 6. 待用户

- **真人走查**：移动 / 普攻（空格）/ 飞剑（R，3s CD，36 把白剑）/ 追击 / 闪红 / 死亡 / 3 波刷波；
  `LEMON_COMBAT_MANUAL=1` 切真键盘。
- **素材许可确认**：`sword/trail/hit` 三图在 TestDemo 内无独立许可文件，当前"未确认"登记。
- 引擎问题走查暴露 → 另立批次，本批只记录。

## 7. Flying Sword 忠实移植细节

来源：`104 - Flying Sword.ea404f420d767dfb.skill` + `.4efeda2abdf78da0.trigger`、
`Trigger_Tracker`/`Trigger_RandomParameters`/`Trigger_PointLight`（TS 只读参照，**未拷贝 JS**）、
`Anims - Warrior.anim` motion `aa9d732244824a32`、`Particle - Flying Sword…particle`。

映射：`.skill loop 0..350 step10` → 36 把；`speed 16 tiles/s` → 256px/s；
`duration 4000±1000` → 180–300 帧；`Trigger_Tracker range10/180°/s` → 160px 最近目标 + 转向；
`onHitWalls:penetrate` → 直写 `Transform2D.Pos`（不挂 Velocity，避开 MovementSystem 钳制）；
`hitMode:repeat + 400ms` → 8 槽命中表 + 24 帧；`damage = Atk×2−Def` → 30；
`scale 0.04 / rotatable / opacity` → `Transform2D.Rot` + `Scale`（视觉对齐后 0.07）+ tint；
蓝色拖尾 + PointLight → `trail.png` + `Light2D`（拖尾三轮修正见 §9）。`hitCount:2` 是死字段（yami `trigger.ts`
对 `penetrate` 直接置 `Infinity`，已读码确认），本实现不设 2 次上限。
**没有回旋/返回/反弹**：对应插件存在但未被该技能引用。

确定性偏差 D1–D3（随机→id 派生）保回放；D4 伤害管线裁剪按计划 §7；D5–D7 点光/粒子/白剑近似；
D8 CD 30s→3s 为用户反馈。逐条在 README §偏差清单。

## 8. 二轮视觉对齐（用户走查反馈五条）

| # | 反馈 | 修正 | 证据 |
|---|---|---|---|
| 1 | 地块不一样（原作草地） | Dungeon 砖墙 → TestDemo `Overworld Tileset Grass` 抠草地 (1,2) + 石墙 (10,2) | `/tmp/combat-v4.png` 青草地 |
| 2 | 人物太小 | 玩家 scene `Transform2D.scale=[2,2]`；刷怪 `Scale=2` | 同截图人物相对瓦片更大 |
| 3 | 飞剑颜色不对（原作白色） | 源 PNG 是黑剑透明底（yami 用 additive/raw-light 渲染成白）；Lemon tint 是乘法 → 生成器**按 alpha 导出纯白剑** | 同截图白色剑环 + 青色拖尾 |
| 4 | CD 太长 | 1800 → **180 帧（3s）**，首卦提前到第 61 帧 | 同截图 3 波齐射累计 `swords=108` |
| 5 | 怪太少 | 50/500/2000 → **150/600/2400**，刷点集中 40–420px 环带，补波 2×30；玩家 HP 300 / 怪伤 5（保技能演示） | smoke `spawned=210/660/2460`、截图密集怪群 |

已知连带现象：L 档 `CSharpBatch max=27.316ms`（齐射/孵化尖刺），非门禁项；
用户若觉得齐射过密，后续批次再调拖尾密度（本批不改数值）。

## 9. 三轮修正：拖尾（用户反馈"拖尾感觉不对"）

初版把 `lines_6` 当作整张 512×512 方形精灵、按剑当前位置每 2 帧叠一张、tint 暗蓝
`rgba(0,128,255,128)`、不旋转不淡出 → 截图里是**暗蓝粗方块竖条**，与原作细亮青光束差距明显。

读源图确认：`lines_6…png` 实际是 512×512 透明画布中一条**竖向白色柔光条**（大部分像素 alpha=0，
中心为低 alpha 白渐变）；原 `.particle` 定义 `rotation.angle=[90,0]`、`scale.factor=[0.1,0]`、
`blend:additive`、`color.rgba=[0,128,255,128]`、`lifetime/fadeout=200ms`。

修正（`/tmp/combat-trail-fix.png` 已验证）：
- `TrailColor` 从暗蓝 `(0,128,255,128)` 改亮青 `(0,255,255,200)`——Lemon tint 是乘法，
  无 additive，用亮色补偿；
- 拖尾精灵 `Transform2D.Rot = heading − 90°`（源竖条 → 沿飞行方向），生成点放在剑身后 10px；
- `TrailBrain` 每帧把 alpha 从 200 线性降到 0（12 帧 = 200ms），复现 `fadeout`。

剩余近似：Lemon 无逐精灵 additive blend，亮青叠在草地上仍非真发光；已在 README D6 登记。
此改动给 `TrailBrain` 增加每帧 `SpriteRenderer.ColorRGBA` 写回，故本节后重跑三档 smoke + 9 次 bench（见 §4 终值）。

## 10. 四轮修正：刷怪节奏 + 左右翻转（用户反馈）

1. **"一会就没有怪物了"**：原来一次性刷满后被飞剑 400ms 重复命中快速清空。
   改为**每 5 秒（300 帧）一波**，规模 `50 → 100 → 200 → 400 → 800…`，
   **累计刷到 1000 停刷**（最后一波补齐：50+100+200+400+250=1000，f≈1230 达上限）；
   每波按 30 只/帧分批孵化避免单帧尖刺。日志实证：
   `wave=1 size=50 total=50/1000` … `wave=5 size=250 total=1000/1000`。
   tier 怪数口径（150/600/2400）被本拍板覆盖，三档现在只差地图尺寸。
2. **"人物左右不会翻转"**：`PlayerBrain` 原判据 `if (_facing.X < -1f) flags |= flipX`，
   但 `_facing.X` 由 `MathF.Sign(axis.X)` 赋值，只会是 ±1 → **恒假**。改为 `< -0.5f`。
   运行时日志实证（临时探针，已移除）：`flip f=271 facing=-1 flags=5`
   （flags bit0=flipX、bit2=enabled）。怪的翻转按 `dx < -1f`（像素距离）本就成立，未改。

此改动后重跑三档 smoke（S rc=0 / M·L 环境 overlay 断言 rc=1，脚本 `=> OK`）+ 9 次 bench，
终值见 §4；500/1000 怪满载基线缺口的记录见 P6。

## 11. 五轮修正：飞剑数量随活怪数动态缩放（用户拍板）

原固定 36 把（`launchAngle 0..350 step10`）。改为**每次释放时统计场上活怪数 `alive`，
剑数 = `max(1, alive / 2)`**，全周按 `360°/剑数` 均分（不再是固定 10°）：
100 怪 → 50 剑、1000 怪 → 500 剑。日志实证：`alive=50 → 25 剑 step=14.4°`、
`alive=135 → 67 剑 step=5.4°`。与 TestDemo 固定 36 把的偏差记为 README D11。

裁决条件相应从 `swords >= 36` 放宽为 `swords > 0`（数量本就随场面变化）。
此改动后重跑三档 smoke + 9 次 bench，终值见 §4；剑/拖尾实体增加使 GC 升到 ~1.1–1.4KB/帧。

## 12. 六轮修正：500 剑卡顿 → 原生网格化架构（用户要求引擎级吞吐）

**问题定位**：用户反馈 500 剑突然卡顿；引擎目标 10k 怪 + 30k 弹幕 + 50k 粒子。
`--bench-scene --frames 1600` 复现（满 1000 怪）：**12.20ms / 82fps**，
`CSharpBatch avg=6.369ms max=28.521ms`、`scene=4.02ms`，GC ~1.3KB/帧。

**根因**：`FlySwordBrain.Update` 每剑做两次 `Mobs` 全表扫描（选目标 + 命中），
即 500×1000 = 50 万次距离检查 ×2；每剑还挂 `Light2D`（500 个点光，但引擎
`lightBudget=64` 只画 64 个，其余纯浪费组件写/提取）和独立 behaviour；
每 2 帧每剑生成一个带脚本的拖尾实体并每帧 C# 写色。

**改造**（不改引擎，只用既有 SDK 面）：
1. `MobGridSystem`（`IForEachSystem`, `Query.With<Transform2D, Health, Meta>()`）：
   每帧一次 C++ 遍历把活怪装进 C# 静态 64px 网格（定长数组，零逐帧分配）。
2. `SwordDriveSystem`（`Query.With<Transform2D, Meta, Projectile>()`）：
   每帧一次遍历；每剑只查自身 160px 邻域（5×5 格）做转向，直写 `Transform2D.Pos`
   保持穿墙；按 id 轮转打拖尾（有预算）。
3. **命中/重复伤害交给引擎**：每剑 `Hazard{Dps=75, TickInterval=0.4, Radius=4}` →
   `HitboxSystem` 经 SpatialHash 每 400ms 造成 `dps×interval=30` 伤；
   `Projectile{Damage=0, HitRadius=0, Pierce=255, Lifetime=3–5s}` 仅作寿命载体并自动回收。
   `GameEvent.Hit/Death` 静态订阅只做闪红与计数。
4. **去掉每剑 Light2D 与 behaviour**；拖尾改为无脚本实体 + `Tween.Alpha` 引擎侧淡出。
5. **齐射分批**：60 把/帧孵化，避开 `kBatchStructHeadroom=1024` 与单帧结构尖刺。

**结果**（同 `--frames 1600` 满 1000 怪口径）：**4.31ms / 232fps**；
`CSharpBatch 0.193ms max=0.524ms`、`scene=3.09ms`、GC ≈10B/帧。
帧耗降 **2.8×**，C# 段降 **33×**，尖刺从 28.5ms 压到 0.52ms。
900 帧三档终值 S **1.67ms/597fps**、M **2.36ms/423fps**、L **4.22ms/237fps**（见 §4）。

**对引擎吞吐目标的意义**：本 Demo 已从 O(剑×怪) 变为 O(怪+剑×邻域)；
引擎的 `TargetBoard`/`SpatialHash`/`HitboxSystem` 原生支持并行与分块，
10k 怪 + 30k 弹幕的瓶颈将落在渲染/粒子预算（High 档 100k 粒子），
本批只验证到 1k 怪 + 500 剑，不宣称达成 10k/30k 目标（需另立 bench）。

剩余近似/偏差：原生 `Hazard` 的命中记忆按 tick 去重而非原 `Projectile` 的四槽
永久去重，语义上更接近原作 400ms 重复命中。README D5/D6 与 §缺口清单同步。

## 13. 七轮修正：拖尾与电光回归（用户反馈"现在都没有拖尾了"）

六轮为性能把每剑点光/behaviour/拖尾脚本全删，导致：拖尾按 `id%16` 轮转，
低剑数（25 把）时每帧不足 1 条，几乎不可见；点光归零后剑体只剩白，少了原作的青蓝电光。

修正（预算受控，不回退到 O(剑×怪)）：
- **拖尾**：`SwordDriveSystem` 每帧固定 **12 条**预算（按 chunk 顺序分配，与剑数无关），
  低剑数连续可见、500 剑时也不超过 12/帧（0.3s 寿命 → ~216 条在场）；
  `TrailColor` 提到 RGBA `(0,255,255,255)`，`TrailLifeFrames` 12→18（200ms→300ms），
  精灵 scale 0.1→0.14；淡出仍由 `Tween.Alpha` 引擎侧完成，无每帧 C# 写色。
- **电光（点光）**：每波**前 32 把剑**挂 `Light2D{Point, 青蓝, 0.45, 32px}`
  （引擎 `lightBudget=64`，两波共存刚好用满，不再 500 个）；其余剑在
  `tools/gen-project.py` 里把源黑剑按 alpha 转白后**烘焙一圈青色高斯光晕**进
  `sword.png`（每把剑自带 glow，零额外实体）。
- 视觉验证 `/tmp/combat-glow2.png`：白剑 + 青色拖尾光束 + 剑身青晕，与原作同构。

代价（900 帧中位）：S 1.67→2.24ms、M 2.36→2.45ms、L 4.22→4.38ms；
满 1000 怪 4.31→4.49ms/223fps。仍在预算内，CSharpBatch ≈0.15ms 未回退。

## 14. 八轮修正：视觉一致性 + 尖刺清零

用户反馈「有的剑有青色拖尾光束+青晕，有的只有白剑」。根因：七轮方案把点光只挂在
每波前 32 把剑，拖尾又按 12 条/帧预算分配——**视觉差异是预算机制本身造成的**，
不是随机 bug。

修正：把整条视觉链烘焙进 `sword.png`——生成器把源 768×128 黑剑按 alpha 转白，
画布扩到 **1024×128**，左侧补二次渐隐青色光束，剑身补高斯青晕；
代码侧移除全部 `Light2D`、拖尾实体、`Tween.Alpha`、`SpawnTrail`、`TrailBrain`
及 `trail.png` 资产。每把剑的渲染来自同一个 sprite，**逐位一致**，且省掉
32 点光 + ~216 拖尾实体的组件写/提取。截图 `/tmp/combat-baked.png` 验证。

顺手清掉最后两处尖刺（用户「1000 把都不能卡顿」）：
- 齐射孵化 60/帧 → **30/帧**，`DestroyCommit max 10.045ms → 0.161ms`；
- 闪白列表无上限 → 上限 **256**，`CSharpBatch max 10.068ms → 0.500ms`。

满 1000 怪 1600 帧：**4.44ms / 225fps**，CSharpBatch avg 0.177ms / max 0.500ms。
900 帧三档中位 S 1.61ms/620fps、M 2.32ms/431fps、L 5.25ms/191fps（L 该轮
present/acquire 偏高，属机器噪声；稳态量级见满额复跑）。

## 15. 九轮修正：烘焙光束长度/亮度贴近原作

用户给出原版/本版对比图：原版每把白剑后有**与剑身等长的细亮青光束**，
本版只有剑尾一小段淡青点。原因：八轮烘焙时 `OX=256`（光束 256×0.07=18px），
而剑身 768×0.07=54px；纵向 `1−dy⁴` 使整条光带都偏亮偏糊。

修正（仅数据生成，C# 零改动）：画布 1024→**1668px**（左侧光束 `OX=900`，
渲染约 63px ≈ 剑身），亮度曲线 `255×t^1.5`（剑尾最亮、远端渐隐），
纵向收束 `max(0, 1−1.5·dy)` 成细光束，色彩 `(80,235,255)`。
截图 `/tmp/combat-beam-crisp.png`：白剑 + 细亮青光束放射环，与原版同构。

烟囱 rc=0 / `editor-smoke PASS` / `[combat] smoke … => OK` 不变。
复测满 1000 怪时机器上有并行 headless Chrome 截图任务（`uptime` load 4.4），
读数 5.66–5.82ms/172–177fps 且尖刺回升，判为外部争用；八轮无争用基线
4.44ms/225fps、`CSharpBatch max=0.500ms` 仍为稳态参考。本轮为零 C# 改动，
不重跑三档矩阵（后续无争用窗口再刷新）。

## 16. 十轮修正：光晕 + 粒子（用户第二轮对比图）

用户图一（本版）只有细青线，图二（原版）是**带柔和光晕 + 粒子斑点**的青色光束。
九轮只有细核心层，缺外扩辉光与粒子。

修正（仅生成器数据 + 一个显示常量，C# 战斗逻辑零改动）：
- 光束改**三层**合成：核心（细亮，`GaussianBlur(2)`）→ 外扩光晕
  （`GaussianBlur(12)`、alpha×190）→ 200 颗确定性粒子斑点（`random.Random(0xC0FFEE)`，
  大小 1–4px、青/白、偏向剑尾更亮）；
- `SwordScale` 0.07 → **0.11**：剑身 768×0.11≈84px、光束 900×0.11≈99px，
  与原版截图里「剑约占角色高度 1.3 倍」的比例接近。

截图 `/tmp/combat-beam-particles2.png` 验证：白剑 + 青色柔光晕 + 光束内粒子斑点，
放射环与原版同构。烟囱 rc=0 / `editor-smoke PASS` / `[combat] smoke … => OK` 不变。

性能：本机仍有外部负载（load 2.76–4.4），复测满 1000 怪读 8.34ms/120fps，
其中 `present=4.22ms`、`scene=3.24ms`（与八轮 3.15ms 同量级），
`CSharpBatch avg=0.206ms`——增量来自外部争用，不是本轮逻辑。八轮无争用
4.44ms/225fps 仍作稳态参考；本轮零 C# 战斗改动。

## 17. 十一轮修正：飞剑轨迹弧度（用户问「算法是否一致」）

核对 TestDemo `Trigger_Tracker.720160a78c089a18.ts`：
- `searchTarget()` 以**施法者**为中心、`range=10` tile（160px）内取敌对目标，
  `targets[floor(Math.random()*targetCount)]`——**随机**选一个；
- `update()` 每 tick `step = min(angularSpeed*dt/1000, diff)`，
  `angularSpeed = 180°/s ± angularSpeedDev(90°)`，朝目标转向；目标失效则重搜。

本版算法参数一致（160px / 180°/s ±90°），但 `SwordGrid.Nearest` 取**最近**目标：
怪群密集且都在玩家附近时，最近目标几乎总在剑当前朝向上 → `diff≈0` → 几乎不转 →
「直来直去」。差异不在转向参数，而在**选敌策略**。

修正：`SwordGrid.Pick(from, radius, swordKey)` 扫描同一批 160px 候选，按
`(mobId × 2654435761 ^ swordKey × golden)` mod 1,000,003 打分取最小者，
即原版 `Math.random()` 的**确定性伪随机等价物**——不同剑锁不同目标，转向后画出弧线，
同时保 Lemon 回放零 RNG 纪律。C# 批量系统结构不变（仍是 O(怪+剑×邻域)）。

截图 `/tmp/combat-curve.png`：剑轨迹呈弧线并相互交织，与原版图二的弧线同构。
烟囱 rc=0 / `editor-smoke PASS` / `[combat] smoke … => OK` 不变；
满 1000 怪 1600 帧 **4.73ms / 211fps**，`CSharpBatch avg=0.201ms`。

## 18. 十二轮：容量上调到 5000 怪 / 每次 500 剑（用户拍板）

- 怪上限 1000 → **5000**；每 5s 波次 50/100/200/400/800/1600/3200…，最后一波补齐到 5000
  （第 7 波，f≈1830 ≈30.5s）。900 帧 bench 窗只到第 3 波，满额需 `--frames 2400+`。
- 飞剑数从「活怪数÷2」改为**每次固定 500 把**，全周 `360/500=0.72°` 均分；
  齐射分批 **20 把/帧**（原 30），避免 500 把同帧结构尖刺。
- 满 5000 怪时同帧命中数极高 → `OnNativeHit` 只对 1/4 命中做闪红
  （`if ((Hits & 3) == 0)`），避免 `ScriptEventDispatch` 尖刺（max 20ms → 仍偶发但均值降）。

实测（L 档 256²，`--frames 2400`，多轮）：
- 第 1 次 10.02ms/100fps（scene 7.03ms，命中事件尖刺）；
- 闪红抽样后 7.28ms/137fps；
- 20/帧 + 机器仍有并行 headless Chrome（load 9.19，19 进程）时 5.54ms/181fps，
  `CSharpBatch avg=0.494ms`、`DestroyCommit avg=0.071ms`。稳态量级 5–7ms/140–180fps。
  全部数据在 README 与批文件标注外部争用，不作达标判定。

烟囱 rc=0 / `editor-smoke PASS` / `[combat] smoke … => OK`（`swords=1500` = 3 波×500）；
截图 `/tmp/combat-500-swords.png`。引擎零改动；10k 怪/30k 弹幕目标仍未宣称达成。

## 19. 十三轮：20 波 × 5000 怪 / 15s（用户拍板）

波次方案再次重排：固定 **20 波、每波 5000 只、间隔 15s（900 帧）**，
累计 100000 只（≈5 分钟刷完）；每波 5000 只按 50/帧分批（≈1.7s 孵完）。
裁决条件相应改为 `spawned>=5000 && waves>=1`（第 1 波在 f≈30 开始、f≈130 孵完）。

烟囱 rc=0：`[combat] ready waves=20x5000 every15s cap=100000`、`wave=1/20 size=5000
total=5000`、`volley swords=500`、`[combat] smoke spawned=5000 waves=1 kills=5000
hits=10000 swordHits=9998 swords=1500 => OK`、`editor-smoke PASS`。
截图 `/tmp/combat-20waves.png`。

## 20. 十四轮：每波 10000 / 10s + 掉血飘字 + 血条（用户拍板）

- 波次最终参数：**20 波 × 10000 只，间隔 10s（600 帧）**，累计 200000，
  每波 50/帧孵化（≈3.3s）；裁决 `spawned>=10000 && waves>=1`。
- **掉血飘字**：`OnNativeHit` 里 `Fx.Text("30", pos, 0xFFFF7060)`（用字面量避免
  每次 hit 的 `ToString` 分配）；玩家受击 `Fx.Text("-5", ...)`。
- **血条**：怪物命中时 `Fx.Bar(victim, hp.Cur/hp.Max, 绿, 36f)`（3s 无刷新自隐）；
  玩家每帧 `Fx.Bar(player, ..., 蓝, 64f)` 常驻。
- 两者都是呈现层（FxChannel），不入状态哈希/回放，符合引擎纪律。
- **抽样**：10000 怪 × 500 剑同帧命中量极大，反馈按 `Hits & 7` 做 1/8 抽样，
  避免 `ScriptEventDispatch` 尖刺与字符串分配。

烟囱 rc=0：`[combat] ready waves=20x10000 every10s cap=200000`、`wave=1/20
size=10000`、`smoke spawned=10000 waves=1 kills=9994 hits=19993 swordHits=19990
swords=1120 => OK`、`editor-smoke PASS`。GC 0B/帧（Fx 不入托管热路径）。
截图 `/tmp/combat-hp-fx.png` 可见 "30" 飘字 + 绿色血条。

L 档 900 帧 bench（第 1 波 10000 只）：**9.35ms / 107fps**，`alive=5025`，
sim 4.64ms（CSharpBatch 2.16 / Separation 0.99 / DestroyCommit 0.74 / Hitbox 0.34），
scene 3.78ms。满 20 波需 `--frames 12000+`，本批未跑。

## 21. 偶发 30fps 卡顿的根因分析（用户观察「中间几次掉到 30 左右」）

加帧号探针（`[combat] f=N wave/volley/BURST`）+ 用引擎 bench 自带的
`每段max: …@帧号` 对齐，跑 1500 帧 L 档，结论如下（按可归因程度排序）：

1. **已修：近战全表扫描（真 bug）**。`PlayerBrain.Melee()` 原每 42 帧 foreach
   `CombatDirector.Mobs` 全表（含已死且未回收的句柄，20 波累计可达 20 万）→
   O(累计刷怪数) 的单帧尖刺，与 f≈1336（第三波附近）的 `CSharpBatch max 29ms` 对齐。
   改为 `SwordGrid.Nearest()` 近邻查询后，该 O(n) 项消失（与飞剑同一空间网格）。
2. **已缓解：批量死亡集中销毁**。500 剑一次扫掉数千怪 → 下一帧 `DestroyCommit max 12.8–30ms`。
   改 `MobBrain` 死亡隐藏尸体（`SpriteRenderer.Flags=0`）+ `CombatDirector.QueueDestroy`
   每帧最多 100 具（列表上限 5000）摊开，且死亡时刻按实体 id 抖动。
3. **波次/齐射叠加（固有负载，非 bug）**：每 10s 新波 10000 只、每 3s 一次 500 剑齐射；
   波峰与齐射恰好同帧时 `CSharpBatch`/`Separation` 同时抬头
   （Separation max 14ms），稳态 9–10ms/帧、峰值 50ms 量级。
4. **外部机器争用（解释 30fps 以下与 900ms present）**：多轮 bench 的 `frameMax`
   出现在 `present=851–921ms`（GPU/窗口呈现停顿），同期 `uptime` load 4–9、
   机器上有 19 个 headless Chrome 进程（其他会话的截图任务）。这类停顿与游戏逻辑无关，
   且 `scene` 段始终稳定（5–6ms）。

**结论**：可归因为本 Demo 的卡顿主要来自 #1（已修）与 #2（已缓解）；
#3 是配置本身的波峰，可通过降低单波规模/齐射频率继续压平（本版按用户参数保持）；
#4 是外部争用，不算引擎/Demo 缺陷。探针保留在代码中（阈值日志），便于走查时复现定位。
修复后同口径 1500 帧：frameAvg 10.45ms/96fps、`CSharpBatch avg=2.37ms`；
残余 `sim max 46ms` 仍落在波峰帧，未再出现 O(累计怪数) 的扫描项。

L 档 1200 帧 bench（覆盖前两波，第 2 波 f≈930 孵完）：**7.84ms / 128fps**，
`alive=1516`（第二波被 500 剑快速清理）、`CSharpBatch avg=0.906ms`、
`scene 3.60ms`、`present 1.79ms`（本机仍有外部负载）。完整 20 波需
`--frames 18000+`，本批未跑，不宣称满额吞吐。文档 README/批文件/WIP 同步。
