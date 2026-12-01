# M9 段后支持批 S6 —— 六万同屏大规模战役性能场（多技能 + 受击闪红 + 地面血迹）

Status: **机器面 done ✅ 2026-11-30**（三档冒烟 `WORKLOAD OK`；首轮实测：对照 `Battle.scene` 17.2ms/58fps，技能关 2 秒射速 38.0ms/26fps，典型档 93.7ms/11fps，典型档 1 秒射速 163.7ms/6fps——编辑器双视口口径；第一热点 `HitboxSystem` 40.9ms；闪红 A/B 批量 +4.6ms vs 事件驱动 +0.85ms；[DevLog](../../DevLog/2026-11-30-s6-battle-skills-bench.md)）。用户收尾时叫停补跑：极限档新判据复判 / 命中系统拆分 / FX 多种子重复**未跑**；许可待确认 = DevLog §6。

> 目标（用户 2026-11-30 拍板）：把 Battle.scene 那种"行军 + 低射速对射"的单一场景扩成**接近真实战役负载**的性能场，先拿到真实数字、找出第一面墙。
> 参数（用户给定）：兵力保持**红 3 万 / 蓝 3 万**；射速 **2 秒 / 1 秒**两档；范围技能**半径 200、常驻 10 个**；极限档**同帧连放 30 个**；**受击闪红**、**地面流血**等特效；技能要多、怪物模型要多（TestDemo 素材可用）。
> **本批只建场 + 测量，不动引擎**（`Engine/` 零 diff）；不是达标承诺。

## 0. 为什么要新工程、为什么不动 svr-test

| 事实（2026-11-30 两路只读调研） | 对本批的含义 |
|---|---|
| 每个 PNG 占一个纹理页，打开项目时全量加载；编辑器上限 253 页、`lemon-game` 运行时上限 243 页；`svr-test` 已有 249 张（运行时已超 6，编辑器只剩 4） | 在 `svr-test` 里加"几个怪 + 一堆特效图"加载不进去 → 新建数据型工程 `demo/battle-test`（`combat-test` 先例），素材重打包成 **6 张图集** |
| `svr-test` 的 `Battle.scene` / `RedVsBlue.cs` 是现有基线 | 一行不动，留作同会话对照 |
| C# SDK 没有相机 API；视野固定 1280×720 世界单位（相机跟随首个脚本实体） | "同屏"靠布阵几何保证（§2.1） |
| `Projectile.homing` 在命中系统里未被使用 | 技能清单不含追踪弹 |
| `Instantiate.Spawn(0, pos)` 不建 `SpriteRenderer`；`GameMain` 必须在全局命名空间（宿主按 `GameMain.Configure` 反射）——均为实现期踩到 | 表现实体改为"图集 id 出生 + 当帧 `SpriteId` 归零"；入口类不进 `namespace Game` |
| 批量系统的查询**每帧**由原生侧 gather 全部匹配实体的组件指针（`ScriptHost::TickBatch`），6 万实体约 1 ms/系统，回调体再轻也免不了 | 闪红系统只在 `FLASH=batch` 时注册，普查改脚本侧抽样——"关"必须是不注册，早退标志省不掉（实测两个空转批量系统 = 2.7 ms/帧） |
| 单 tick 结构操作余量 1024（D5 指针失效防护，超了报红字并跳过本帧剩余批量块） | 播种 700/帧；区域齐放 30 个 = 150 次创建 |
| 弹体被消耗时也发 `Death` 事件；`Hazard` 命中的 `Hit` 事件只带伤害值（payload[1..2] 为 0） | Death 处理器必须按 `Health` 过滤；命中位置要读受击者 `Transform2D` |
| `--bench-scene` 是 `lemon-editor` 参数（预热 240 帧 + 逐系统分解）；`lemon-game --frames` 只出总帧率（单视口） | 两种都跑：前者定位瓶颈，后者看端到端 |
| `tools/editor-regression.sh` 启动时会杀掉带 `--bench*`/`--frames*` 的后台进程 | 每次测量前 `pgrep -fl "lemon-editor\|lemon-game"` 确认机器安静 |

## 1. 负载规格

### 1.1 同屏几何

- 视野 = x ∈ [-640, 640]、y ∈ [-360, 360]（导演实体在原点）。
- 每边 **30,000**：180 行（间距 4.0 px，占满 720 高）× 167 列（间距 3.8 px，纵深 ≈ 631 px）；红在左半屏、蓝在右半屏，前沿隔 8 px。开局 6 万全部在屏内。
- 单位缩放 0.25（16×32 格 → 4×8 px，可见肢体 ≈ 4×4 px）。**该密度下半径 200 的圆 ≈ 8,270 个单位**（不是 10 px 间距时的 1,250）。
- 行军 = 全员 `Patrol` 镜像穿中（同 Battle.scene，速度 60 px/s）；无 Chase。
- 分离力：`Physics.Separation(radius: LEMON_BSK_SEPR, maxNeighbors: 2, densityCap: 6)`，默认半径 12（Battle.scene 用默认 32，但那是 10 px 间距）。**由抽样普查报 `onscreenFracMin`（窗内屏内占比最低值），低于 0.6 裁决行直接判 `WORKLOAD FAIL`。**

### 1.2 单位（11 型，双方混编，按队伍染色）

| 行号 t | 来源（TestDemo `Assets/Dungeon Assets/`） | HP | 备注 |
|---|---|---|---|
| 0–5 | `dungeon_monster_{0,1,2,4,5,9}`（128×32，8 帧） | 45 | 怪物 6 型 |
| 6–10 | `dungeon_hero_{0,3,4,6,7}`（144×32 取前 8 帧） | 70 | 英雄 5 型；施法者从中产生 |

- 每个单位：`Meta.Team`（红 1 / 蓝 3）、`SpriteRenderer.ColorRGBA` = 队伍色、`Transform2D.Scale = 0.25`、`Velocity`（朝中线 60 px/s）、`Patrol{A=出生位, B=镜像位}`、`Knockback{Decay=8}`、`Health`、`Animator2D{ClipId=WalkClips[t], Loop=1, PlayOnStart=1, Speed=0.9+r×0.3}`、`Shooter{ProjectileId=Bullet 预制体低 32 位, Interval=射速档×(0.9+r×0.2), Range=320, TargetTeam=敌队, TargetPolicy=1, Cooldown=r×Interval}`。
- 队伍色（RGBA 序 r\|g<<8\|b<<16\|a<<24）：红 `0xFF6E6EFF`、蓝 `0xFFFF8C6E`；受击闪红 `0xFF4040FF`，持续 6 帧。
- 子弹预制体：伤害 8 / 速 320 / 判定半径 6 / 寿命 2.0 s / 不穿透 / 击退 40，显示缩放 0.2。
- **施法者**：每边 12 个英雄型单位（缩放 0.4、HP 400），计入 3 万兵力；阵亡后在补充兵里重生。

### 1.3 兵力保持

- 开局分帧播种 350/边/帧（86 帧铺满）。700/帧 < 批量结构余量 1024——初版 750×2 触发引擎 D5 指针失效防护红字（"单 tick 窗口内结构操作超出结构余量"）。
- `Death` 事件里凡是带 `Health` 的 = 单位阵亡：`alive[队]--`、`refill[队]++`。
- 每帧每边最多补 300，**且只补阵亡缺口**（`refill` 计数），补在本方后半屏（|x| ∈ [560, 636]，y 全高，LCG 抖动）。
- 裁决行报 `aliveMin`（事件记账）与 `aliveEst` / `onscreenMinEst` / `onscreenFracMin`（抽样普查：每 30 帧沿单位 id 环按步长取 2,048 个句柄各读一次 `Health` / `Transform2D`，估算存活数与屏内数，每次 ≈ 0.1 ms），用于判断"保持"与"同屏"是否成立。

### 1.4 技能清单（7 个，全部用原生件搭：Hazard / Projectile / Velocity / Animator2D）

伤害值互不相同，脚本侧按 `Hit.P0` 分类计数。

| # | 技能（TestDemo 对应） | 每次释放 | 节拍（每边） | 伤害 / 命中 |
|---|---|---|---|---|
| 1 | 火墙（301 Fire Wall） | 1 个区域：半径 200，持续 4 s，tick 0.4 s | 常驻 6 个 | 4 / tick |
| 2 | 毒沼（003 Poison） | 1 个区域：半径 200，持续 8 s，tick 0.5 s | 常驻 4 个 | 2 / tick |
| 3 | 旋风（302 Cyclone） | 2 个移动区域：半径 80，速 120 px/s，持续 5 s，tick 0.4 s | 每 180 帧 | 5 / tick |
| 4 | 冲击波（903 Spark） | 18 发朝敌方的 120° 扇面弹：速 320，穿透 1，判定 6，寿命 3 s | 每 150 帧 | 6 |
| 5 | 箭雨（204 Rain of Arrows） | 120 支下落箭：速 420，穿透 2，判定 5，寿命 1.2 s；分 3 帧每帧 40 支 | 每 300 帧 | 7 |
| 6 | 飞剑（104 Flying Sword） | 36 把放射状：Hazard 半径 14 tick 0.4 s + 速 256 寿命 3–5 s 的载体 | 每 300 帧 | 30 / tick |
| 7 | 火球（300 Fire Ball） | 8 发扇形（±42°）：速 200，判定 16，寿命 4 s | 每 120 帧 | 15 |

- 初版冲击波全向放射、火球 128 px/s × 3 s：大半弹体飞向本方后方或射程不够，实测命中只有 7 次/秒和 6 次/秒，改为上表的扇面与射程。

- 区域落点 = 敌方随机施法者位置 ± 40 px（LCG）；技能 3–7 从本方随机存活施法者释放；蓝方节拍错开半个周期。
- **区域实体** = 1 个逻辑实体（地面圈 + `Hazard` + `Projectile` 寿命载体）+ 4 个火焰/烟雾循环动画实体；火墙 tick 相位按序号错开 0.013 s（`LEMON_BSK_SYNC_TICK=1` 时全部同相 = 同帧齐爆的最坏情况）。
- **档位**（`LEMON_BSK_SKILLS`）：`off` = 不放任何技能；`typical` = 常驻 10 个区域（火 6 / 毒 4）+ 技能 3–7；`extreme` = typical + 每 360 帧同帧连放 30 个火墙（`LEMON_BSK_BURST`）。

### 1.5 特效

| 特效 | 实现 | 抽样与预算 |
|---|---|---|
| 受击闪红 `list`（默认） | 事件驱动 + 到期桶：命中时记开地址哈希表（容量 2^19、每帧清 1/60 段），首次入桶的单位读一次队色、写一次闪红；到期帧逐条写回队色（被续闪的顺延到新桶）。无批量系统、无全表扫描 | 全量命中都记 |
| 受击闪红 `batch`（A/B 档） | `Hit` 事件只记表；批量系统 `BattleFlashSystem` 每帧扫 `SpriteRenderer+Meta`，按表把队色与闪红色互相改写（span 直写） | 全量命中都记 |
| 受击闪红 `naive`（A/B 档） | `Hit` 事件里读改写 `SpriteRenderer`，到期列表逐个还原（combat-test `Flash` 同款，上限 65,536 条） | 全量命中都处理 |
| 兵力普查 | 脚本侧抽样（见 §1.3），不走批量系统 | 每 30 帧 ≈ 0.1 ms |
| 地面血迹 | 2,048 个隐藏实体的环形池（`fx_blood` 16 形单帧 clip，`SortOrder=-10`）；复用 = 写 `Transform2D` + `SpriteRenderer` 两次 | 每 8 次命中取 1（小渍），每次阵亡必取（大渍）；每帧上限 48 |
| 受击火花 | `fx_hit` 单次播放 7 帧实体 + `Projectile` 寿命载体 0.3 s | 每 32 次命中取 1，每帧上限 6 |
| 伤害飘字 | `Fx.Text`（引擎原生池 512），整数标签缓存 | 每 16 次命中取 1，每帧上限 12 |
| 区域/技能表现 | 见 §1.4 | 随技能 |

- `LEMON_BSK_FX=0` 关闭血迹 / 火花 / 飘字；`LEMON_BSK_FLASH=off` 关闭闪红。
- 表现层抽样（血迹 / 火花 / 火焰旋转 / 诊断抽样）走独立随机流 `RandFx`，不占玩法流。**但特效实体本身会改变单位的创建顺序**，而子弹命中谁取决于候选顺序——所以 FX 开 / 关仍是两条不同轨迹（区域命中 11.9 万 vs 7.9 万/秒），FX 的 A/B 要靠 `LEMON_BSK_SEED` 换种子多次重复取均值。
- **所有带切片格的实体一律"用图集 id 出生、当帧把 `SpriteId` 归零"再挂 `Animator2D`**：图集整图会在出生当帧以整页尺寸闪现（区域缩放 3.1× 时一帧就是 1600² px 的过度绘制）。注意不能直接 `Instantiate.Spawn(0, pos)`——引擎在 spriteId=0 时**连 `SpriteRenderer` 都不建**（`ScriptHost.cpp` `NativeSpawnSprite`），动画系统就没有落点；`SpriteId` 归零后提取器按无效贴图跳过，出生当帧不可见，下一帧动画系统写入正确格。

### 1.6 开关（环境变量，前缀 `LEMON_BSK_`）

| 变量 | 取值 | 默认 |
|---|---|---|
| `PER_SIDE` | 1000–60000 | 30000 |
| `FIRE` | 秒，> 0 | 2 |
| `SKILLS` | `off` / `typical` / `extreme` | `typical` |
| `ZONES` | 常驻区域数 | 10 |
| `BURST` / `BURST_PERIOD` | 极限档同帧连放数 / 周期帧 | 30 / 360 |
| `SYNC_TICK` | 1 = 区域 tick 同相 | 0 |
| `FLASH` | `off` / `list` / `naive` / `batch` | `list` |
| `FX` | 0 / 1 | 1 |
| `FRAMES` | 总帧数（裁决行时点 = `FRAMES-30`） | 1800 |
| `SEPR` | 分离半径 | 12 |
| `SEED` | 玩法流种子（换一条战场轨迹） | `0x9E3779B97F4A7C15` |

## 2. 硬约束

- `Engine/`、`demo/svr-test/` 零 diff；`Templates/` 零 diff。
- 零 RNG：只用 LCG；零逐帧托管分配（稳态 `gcAllocPerFrame` ≈ 0）；热路径不用 LINQ / 闭包 / 字典。
- 静态状态随 `Events.PlayResetHook` 复位（静态字段跨局存活 = SDK 纪律）。
- `SpriteRenderer` 一律读改写（`default` 的 Flags = 0 = 禁用）。
- 结构命令预算：区域齐放 30 个 = 150 次创建；血迹池预热 256/帧；火花 ≤ 6/帧；播种 700/帧（余量 1024）。
- 批量系统按开关注册：仅 `FLASH=batch` 这个 A/B 档才由 `GameMain.Configure` 注册 `BattleFlashSystem`（环境变量在 Configure 期已可读，combat-test `GameMain` 同款）；默认 `list` 档不走批量系统。
- 资产 GUID = 名字哈希（`battle-test/` + 相对路径，combat-test 同款，过 guid-lint R5）；单源 = 生成物 `Assets/Scripts/BattleAssetIds.g.cs`。

## 3. 实现分解

### 3A 素材生成器 `demo/battle-test/tools/gen-project.py`（`flash-implementer`）

- 用法（`Lemon/` 根）：`python3 -I demo/battle-test/tools/gen-project.py [TestDemo/Assets 路径]`；缺省 `/Users/ngcin/GameProjects/Games/TestDemo/Assets`。重跑逐字节一致（`hash`/`importedAt` 恒 0，JSON 键序固定）。
- 源文件一律按"去掉哈希的文件名 + 任意 `.xxxxxxxxxxxxxxxx` 后缀"glob，必须恰好 1 个命中，否则报错退出。
- 像素画（`units`、`bullet`、`fx_hit`、箭）不缩放或 NEAREST；512×512 粒子图用 LANCZOS 缩。

| 产物 | 规格 | 来源（TestDemo `Assets/` 下） |
|---|---|---|
| `Assets/units.png` | 128×352，格 16×32，8 列 × 11 行 | 第 0–5 行 = `Dungeon Assets/dungeon_monster_{0,1,2,4,5,9}` 原样；第 6–10 行 = `dungeon_hero_{0,3,4,6,7}` 裁前 128 px |
| `Assets/fx_blood.png` | 256×256，格 64×64，4×4 | `Particles/Basic/ding blood/` 按文件名排序后每隔 3 个取 1，共 16 个，LANCZOS |
| `Assets/fx_zones.png` | 512×512，格 128×128，4×4 | 0–7 = `Particles/Color/fire/fire_{8,12,16,20,24,28,32,36}`；8–11 = `Complex/smoke/smoke2_{1,8,16,24}`；12 = `Basic/targets/target_26`；13 = `Basic/targets/target_2`；14 = `Basic/spiral/spiral_15`；15 = `Color/magic particles/magic_particles_3` |
| `Assets/fx_proj.png` | 256×128，格 64×64，4×2 | 0,1 = `Sprite - Spark` 第 0、2 帧（63×32 居中不缩放）；2 = `Sprite - Fire Ball` 首个 68×54 → 64×51；3 = `Sprite - Fire Ball - Burn` 第 0 帧 45×90 → 32×64；4 = `Sprite - Sword` 第 0 列 128×128 → 64×64；5 = `Dungeon Assets/Dungeon Weapons/dungeon_weapon_22`（16×32，NEAREST ×2）；6 = `Complex/muzzle flash/muzzle_flash_18`；7 = `Color/energyball/energyball_4` |
| `Assets/fx_hit.png` | 224×32，格 32×32，7×1 | `Sprite - Spark Hit` 原样 |
| `Assets/bullet.png` | 16×16 单图 | 拷 `Lemon/demo/svr-test/Assets/bullet.png` |

- clip（`Assets/Animations/`，共 41 个，格式同 `svr-test/Assets/hero-walk.clip`）：

| clip | 帧 | fps / loop |
|---|---|---|
| `walk_00..10` | `units` 第 `t×8+4..7` 格 | 10 / 循环 |
| `blood_00..15` | `fx_blood` 第 k 格 | 1 / 单次 |
| `fire_loop` | `fx_zones` 0–7 | 10 / 循环 |
| `smoke_loop` | `fx_zones` 8–11 | 6 / 循环 |
| `ring` / `spiral` / `fog` | `fx_zones` 第 12 / 14 / 15 格 | 1 / 单次 |
| `hit_once` | `fx_hit` 0–6 | 28 / 单次 |
| `proj_00..07` | `fx_proj` 第 k 格 | 1 / 单次 |

- 其余产物：`Prefabs/Bullet.prefab`（仿 `svr-test/Prefabs/Bullet.prefab`，`spriteGuid` = `bullet.png` 的十进制 GUID、`spriteId: 0`、缩放 0.2、`sortOrder: 3`）+ `.meta`；`project.lemon`（仿 combat-test：`engineVersion 0.5.0-m9`、`name battle-test`、`entryScene Scenes/BattleSkills.scene`）+ `project.lemon.meta`；`README.md.meta`；`Assets/Scripts/*.cs` 与 `Game.csproj` 的 `.meta`（运行时按实际存在的文件 glob）；`Scenes/BattleSkills.scene`（`Battle.scene` 同构，`class = BattleSkills`、`tag = BattleDirector`、`guid = 1802026113000010001`、`name = battle-skills`）；`Assets/Scripts/BattleAssetIds.g.cs`（**必须与主会话预置的现文件逐字节一致**——参考实现 `/tmp/lemon-s6-coord/gen_ids.py`）。

### 3B 战场脚本 `demo/battle-test/Assets/Scripts/`（`deepseek-implementer`）

| 文件 | 职责 |
|---|---|
| `Game.csproj` | 与 `svr-test/Assets/Scripts/Game.csproj` 同构（仅注释不同） |
| `GameMain.cs` | **全局命名空间**。`Configure()`：`Behaviours.Register<BattleSkills>()`；仅当 `LEMON_BSK_FLASH=batch` 时 `Scripting.Register(new BattleFlashSystem())` |
| `BattleConfig.cs` | 开关解析（`LEMON_BSK_*`）、常量（几何 / 单位表 / 颜色 / 技能参数 / 预算）、共享 LCG、运行时解析出的 spriteId / clipId |
| `BattleSkills.cs` | 导演 `BattleSkills : LemonBehaviour`：播种、兵力保持、施法者、技能调度（区域保持 + 齐放 + 技能 3–7 节拍）、抽样普查、HUD、计数与裁决行、存档键 |
| `BattleCasts.cs` | 技能清单：7 个技能的实体搭建（纯原生件）；`SpawnEntity` / `SpawnVisual(...)` 工具 |
| `BattleFx.cs` | `static class BattleFx`（闪红三档：list 到期桶 / batch / naive；血迹环形池 / 火花 / 飘字 / 命中分类；表现层随机流）+ `sealed class BattleFlashSystem : IForEachSystem`（仅 batch 档注册） |

- 参照实现：`demo/svr-test/Assets/Scripts/RedVsBlue.cs`（播种 / 单位搭建 / HUD / 存档键）、`demo/combat-test/Assets/Scripts/CombatDirector.cs`（`Flash` / `QueueDestroy` / 飘字预算 / Hazard+Projectile 载体写法 / GC 采样）、`SwordSystems.cs`（`IForEachSystem` 写法）。
- SDK 事实：`IForEachSystem.ForEach(ref readonly Chunk chunk)`、`chunk.Span<T>()` 可直写、`chunk.Entities[i].Id`；`Instantiate.Spawn(spriteId, pos)`；`Fx.Text(string, Vec2, uint)`；`Ui.Set(key, text, frac)`；`Save.SetString/Flush`；`Events.ReceivedCount`、`Events.PlayResetHook`。
- 计数器与裁决：测量窗 = `[240, FRAMES-30)`；窗首清零；窗尾打印一行 ASCII（`FRAMES` 由 `tools/bench.sh` 随 `BSK_FRAMES` 自动传入）：
  `[bsk] verdict perSide= fire= skills= flash= fx= alive=r,b aliveMin=r,b aliveEst= onscreenMinEst= onscreenFracMin= hitsPerSec= zoneHitsPerSec= deathsPerSec= perSkill=fire,poison,cyclone,spark,arrow,fireball zoneHits=fire,poison,cyclone,sword bulletHits= zonesAliveMax= burstMax= flashPeak= gcBpf= => WORKLOAD OK|FAIL(原因)`
  - `WORKLOAD OK` 判据（防假通过，只判负载是否真发生，不判帧率）：技能关 = `hitsPerSec ≥ 2000` 且双方 `aliveMin ≥ 0.9×perSide`；技能开 = `zoneHitsPerSec ≥ 2000` 且双方 `aliveMin ≥ 0.8×perSide`；极限档另加 `burstMax ≥ BURST`；任何档 `onscreenFracMin ≥ 0.6`。兵力下限按档：off 0.9 / typical 0.8 / **extreme 0.5**（一波 30 个区域同帧落下会瞬间打掉上万单位、超过补充上限，兵力必然下探——这是负载的结果不是负载没发生）。
  - 存档键 `bsk.steps / bsk.red / bsk.blue / bsk.onscreen / bsk.hitsPerSec`（每 30 帧写一次）。
- 确定性旁证：同一配置在 `lemon-editor --bench-scene` 与 `lemon-game --frames` 两个宿主下裁决行逐位相同（命中 137,811.8/s 等）。
- 构建命令（编辑器同款）：`dotnet build demo/battle-test/Assets/Scripts/Game.csproj -c Release --nologo -v q -o demo/battle-test/.lemon/bin`。

### 3C 主会话

审核两路产出 → 构建 DLL → 无头打开工程刷新清单 → 各档位短程冒烟 + 截图目检 → 机器安静后跑测量矩阵 → 落账（DevLog / 08 §3 / README / WIP）→ 拷入主树。

## 4. 测量矩阵与命令

```bash
cd /Users/ngcin/ZCodeProject/GameEngine/Lemon && pgrep -fl "lemon-editor|lemon-game"   # 必须为空
WT=build/worktrees/m9-s6; P=$WT/demo/battle-test
E=./build/mac/Editor/lemon-editor; G=./build/mac/Engine/Entry/lemon-game
# 逐系统分解（预热 240 + 测量 1560 帧）
LEMON_NO_ACTIVATE=1 LEMON_BSK_*=… $E --project $P --scene "$PWD/$P/Scenes/BattleSkills.scene" --bench-scene --frames 1800
# 端到端单视口帧率 + 截图
LEMON_NO_ACTIVATE=1 LEMON_BSK_*=… $G --project $P --scene Scenes/BattleSkills.scene --frames 1800 --screenshot /tmp/bsk-<档>.png
```

| 编号 | 配置 | 回答的问题 |
|---|---|---|
| R0 | `SKILLS=off FLASH=off FX=0 FIRE=2` | 6 万纯行军对射的底 |
| R1 | 同 R0，`FIRE=1` | 射速翻倍的代价 |
| R2 | `SKILLS=typical FLASH=batch FX=1 FIRE=2` | 典型档全负载 |
| R3 | 同 R2，`FIRE=1` | 典型档 + 高射速 |
| R4 | `SKILLS=extreme`（其余同 R2） | 30 个同帧齐放的尖刺 |
| R5 | R2 的 `FLASH=off` / `FLASH=naive` | 闪红的代价、写法差异 |
| R6 | R2 的 `FX=0` | 血迹 / 火花 / 飘字的代价 |
| R7 | R4 的 `SYNC_TICK=1` | 同帧齐爆的最坏情况 |
| 对照 | `svr-test` 的 `Battle.scene` 同会话首尾各一次 | 与 11-22 数字对接 |

- 先每档 1 次看全貌；关键档（R0 / R2 / R4）再取 3 次中位。记 `frameAvg` / `fps` / 尖刺帧数 / sim 逐系统前五。
- HiDPI 口径与既有 bench 命令一致（不设 `LEMON_NO_HIGHDPI`），并在 DevLog 写明。

## 5. 出口判据（机器面）

- 生成器重跑逐字节一致；产物 = 6 PNG + 41 clip + 1 预制体 + 场景 + 清单外文件齐；`BattleAssetIds.g.cs` 与预置一致。
- `dotnet build` 0 error；新增 0 warning。
- 各档位 600 帧冒烟跑通：裁决行 `=> WORKLOAD OK`、脚本异常 0、`lemon-game --screenshot` 目检（单位可见、区域可见、血迹可见、无整图集闪现）。
- `Engine/`、`demo/svr-test/`、`Templates/` 零 diff；`tools/guid-lint.sh` rc=0。
- 测量矩阵数据 + 结论落 DevLog；08 §3 登记为手动 bench（只报数）。

## 6. 风险与回退

| 风险 | 缓解 |
|---|---|
| 半径 200 的区域在 3.8×4 px 密度下覆盖 ≈ 8,270 单位 → 单次 tick 事件洪峰（齐放 30 个 ≈ 25 万条） | 这正是要测的墙；tick 相位默认错开，`SYNC_TICK=1` 测最坏情况 |
| 分离力把军队摊出屏 | `SEPR` 可调 + 普查 `onscreenMin` 兜底 |
| 2 s / 1 s 射速下每秒 3–6 万发子弹的生成 / 销毁 / 事件 | 如实测量；`aliveMin` 判断补充是否跟得上 |
| 并行会话的回归会杀掉 bench 进程 | 测前 `pgrep`；被杀即重跑 |
| 同一配置两次运行的 sim 逐位相同（确定性），但相邻配置之间帧时间差 < 10% 时被环境噪声淹没（实测"闪红关"比"闪红开"还慢 7%） | A/B 归因看逐系统计时（CSharpBatch / ScriptEventDispatch / scene），不看总帧时间；总帧时间交错多轮取中位 |
| `svr-test` 风格 HUD 字符串分配污染 GC 指标 | HUD / 存档每 30 帧一次，指标里注明 |

## 7. 待用户与后续（不在本批）

- 测量结果出来后决定：是否立项原生侧聚合（Hazard 逐命中事件 / 原生受击闪红 / `HitboxSystem` 并行）、是否把本场景登记为带判据的回归门禁、是否要脚本侧相机缩放（或落 ADR-028）。
- "6 万同屏 + 大规模技能 稳定 60fps"是否作为引擎目标 = 用户裁决。
- 未覆盖：近战单位（`SwarmAgent` v1 单目标，不适配军团对冲）、追踪弹（原生未实现）、死亡动画 / 尸体。

## 8. 追加：编队代理（squad）A/B（2026-12-01）

**目的**：验证"逻辑降维"路线——视觉仍 6 万兵，逻辑侧只跑 600 个编队（每边 300 队 × 100 名成员），伤害 / 死亡 / 索敌按队结算。这是对 §7 中"是否立项优化批 / 60fps 目标"回答的前置实验，仍**不改引擎**。

**交付**：

- `Scenes/BattleSquad.scene` + `SquadBattle.cs` / `SquadFx.cs`；成员只有 Transform2D / SpriteRenderer / Animator2D / Hierarchy（无 Meta / Health / Velocity / Shooter，不进命中、分离、AI）；编队根扛 Health。
- `Prefabs/SquadRed|Blue.prefab`（生成器；1 根 + 100 成员子树，队伍色烘进 SpriteRenderer，clipId 运行时补写）。
- `bench.sh` 增 `BSK_SCENE`；裁决行增 `mode=squad` 与 `visible / visibleMin`。
- P0 观感（用户 12-01 反馈）：开局 200px 向中线推进、队根摆动 + 前排推挤、3 种有机阵型 + 抖动、成员动画相位/速度去同步、成员显形数 ∝ 队 HP（渐进伤亡）、阵亡/补员渐进显形、齐射目标分散到前 3 列。

**结果**（同机同二进制，editor 双视口 1800 帧）：逐单位 111.7ms / 9fps / sim 87.0 → squad 20.6ms / 49fps / sim 6.5（−92.5%）；`lemon-game` 66.1fps。剩余大头 = 渲染提取 8.5–9.6ms。完整数据、口径与遗留见 [squad A/B DevLog](../../DevLog/2026-12-01-squad-proxy-ab.md)。

**出口判据**：单元模式回放裁决行逐位不变（144,383.8 / 131,571.2 / 9,566.2）；squad 裁决 `WORKLOAD OK`；生成器重跑逐字节一致；红字 0；`Engine/` 零 diff。**全部达成**。未跑：squad 的 1 秒 / extreme / FX=0 / 多种子；P1 混合前线（接触带 1–2k 真单位）未做。

**待用户**：squad 模式是否作为 `battle-test` 的正式第二模式保留（当前是 demo-only，未进引擎）；是否值得继续 P1 混合前线；"60k 视觉 + 编队逻辑"是否作为 SLG 类产品的目标口径。
