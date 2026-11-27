# M9 插队批 q2 —— 战斗场景验证 Demo（tilemap + 玩家 + 怪物 + 技能）
Status: done (机器面 2026-11-26，含同日飞剑修正 + 二轮视觉对齐) — 真人走查 = 用户窗口
> **2026-11-27 追记**：用户点名新增 **P = Fire Orbit 环身火球**（8 颗 / 90px 轨道 / 240°/s /
> 持续 8s / CD 10s；原生 `Hazard` + `Projectile`，`OrbitDriveSystem` 批量驱动；
> 素材 = TestDemo `300 - Fire Ball` 60 帧重排 128×48 格）。S 档烟囱
> `orbCasts=1 orbHits=1512 => OK` + `editor-smoke PASS`；
> [DevLog](../../DevLog/2026-11-27-combat-test-orbit-skill.md)。
> **二轮视觉对齐（用户走查反馈）**：① 地块 Dungeon → TestDemo **Overworld Grass 草地** + 石墙；
> ② 角色视觉 **2×**；③ 飞剑**纯白**（源 PNG 黑剑透明底，按 alpha 导出）；④ CD 30s → **3s**；
> ⑤ 怪数 50/500/2000 → **150/600/2400** 且集中刷在视口内；玩家 HP 300 / 怪伤 5（保技能演示）。
> **三轮修正（拖尾）**：`lines_6` 柔光条旋到剑飞行方向 + 亮青 12 帧淡出（原为暗蓝方块）。
> **四轮修正（刷怪/翻转）**：改为每 5s 一波 50/100/200/400… 累计 1000 停刷；
> 修玩家 flipX 恒假 bug（`facing` 是 ±1 却判 `< -1`）。原值偏差 D1–D10、
> **五轮修正（飞剑数量）**：剑数 = 场上活怪数 ÷ 2（100→50、1000→500），全周均分。
> **六轮修正（性能）**：500 剑卡顿 → 两个 IForEachSystem + C# 空间网格 + 引擎原生
> `Hazard`/`Projectile` 命中与寿命，去掉每剑脚本/点光；满 1000 怪 12.20ms/82fps →
> 4.31ms/232fps，CSharpBatch max 28.5ms → 0.52ms。
> **七轮修正（拖尾/电光）**：每帧 12 条拖尾预算 + 亮青 0.3s Tween 淡出；
> 每波前 32 把剑挂点光（引擎 lightBudget=64）+ 其余剑烘焙青色光晕；
> 满 1000 怪 4.49ms/223fps。
> **八轮修正（一致性 + 尖刺）**：光束/青晕烘焙进 `sword.png`（1024×128），移除全部点光/拖尾
> 实体使每把剑逐位一致；齐射 30/帧 + 闪白列表上限 256 → 满 1000 怪 4.44ms/225fps，
> CSharpBatch max 0.500ms。
> **九轮修正（贴原作光束）**：烘焙光束 18px→63px（画布 1024→1668）、细亮青色收束，
> 逐把一致；仅数据改动，截图 `/tmp/combat-beam-crisp.png`。
> **十轮修正（光晕/粒子）**：光束三层（软光晕 + 细亮核心 + 200 颗粒子斑点）、
> `SwordScale` 0.07→0.11 贴近原版比例，截图 `/tmp/combat-beam-particles2.png`。
> **十一轮修正（轨迹）**：核对 `Trigger_Tracker` = 施法者 160px 内**随机**选敌 + 180°/s±90°
> 转向；本版原先用最近目标导致直行，改为 `(目标id×剑id)` 哈希伪随机选敌（零 RNG），
> 轨迹呈弧线，截图 `/tmp/combat-curve.png`。
> **十二轮（容量上调）**：怪上限 5000、每次固定 500 剑、齐射 20/帧、命中闪红 1/4 抽样；
> 满 5000 怪 2400 帧约 5.5ms/181fps（外部负载大，不作达标判定）。
> **十三轮（波次重排）**：20 波 × 5000 只 / 15s（累计 100000），飞剑仍每次 500 把；
> 烟囱 `spawned=5000 waves=1 => OK`，1200 帧前两波 7.84ms/128fps。
> **十四轮（最终）**：每波 **10000 只 / 10s**（累计 200000）+ 掉血飘字 `Fx.Text` + 血条 `Fx.Bar`
> （命中 1/8 抽样，Fx 不入回放）；烟囱 `spawned=10000 => OK`，900 帧 9.35ms/107fps。
> **卡顿排查（15 轮）**：偶发 30fps = 近战 O(累计怪) 全表扫描（已改网格近邻）+ 批量死亡
> 集中销毁（已改 ≤100/帧）+ 波峰叠加 + 外部 headless Chrome 争用；探针日志保留。
> 终版见 DevLog §7–§21 / README。
> **同日用户反馈追记**：初版 R 技能用 Spark 弹道，未参照 TestDemo 的 **Flying Sword**——
> 该技能正是用户做 Lemon 的起因。按用户拍板「忠实移植并替换」重做：36 把环射 / 256px/s /
> 4s±1s / 160px 追踪 180°/s / 穿墙穿人 / 400ms 重复命中 / `Attack×2−Defense` / 30s CD /
> 蓝色拖尾 + 点光；随机项改为确定性以保回放。§1.1 的 Fire Ball 弹道条目**已被取代**。
> 详见 [DevLog §7](../../DevLog/2026-11-26-m9-q2-combat-scene-validation.md) 与 README 偏差清单 D1–D8。
> 机器面收口：[DevLog 2026-11-26](../../DevLog/2026-11-26-m9-q2-combat-scene-validation.md)；
> 三档 `--bench-scene` 各 3 次全 rc=0 / `editor-smoke PASS` / 烟囱 `=> OK`。
> 偏离记录：① 素材实际许可 = CC0（0x72 Dungeon Tileset II），yami MIT 仅编辑器代码；
> ② 三档地图尺寸不可运行时切换 → 三场景（`Combat`/`CombatM`/`CombatL`）由同一生成器产出，
> `LEMON_COMBAT_SCALE` 必须与 `--scene` 配对；③ `--bench-scene` 无 `tier=`/托管分配字段，
> tier 按日志无降档推定，GC 由脚本侧自采。详见 README 缺口清单。

> 目的：用真实素材做一个最小战斗场景，验证 Lemon 的功能面，并补上 tilemap / 大地图 / 常态游玩档目前缺失的性能基线。**不是做游戏**，不做手感打磨。
> 素材来源：`/Users/ngcin/GameProjects/Games/TestDemo`（Yami RPG Maker 1.0.147 工程，数据全 JSON）。许可见 §1.1。
> 2026-11-26 用户拍板：范围取「最小闭环」，性能验证「只记基线」。同日两路只读核实完成，事实见 §1、§4。均为读码与读素材，未实跑。

## 0. 范围（只做这些）

| 要素 | 内容 |
|---|---|
| 场景 | 1 张 tilemap 战斗地图（Dungeon 瓦片，cell 16），瓦片碰撞挡人 |
| 玩家 | 移动、普攻（近战，Space）、1 个技能（远程弹道，R）；血量、受击反馈、死亡 |
| 怪物 | 1 种：追击 + 近战；分波刷新；血量、受击反馈、死亡 |

受击反馈用「染色闪红 + 击退」：素材没有 hurt 帧，引擎也没有闪白（G1）。
朝向只有左右镜像，以素材实际为准。

## 1. 素材与落位

### 1.1 素材定选（路径相对 `TestDemo/Assets/`）

| 用途 | 文件 | 规格 |
|---|---|---|
| 玩家 | `Dungeon Assets/dungeon_hero_3.0353d952111812c9.png` | 144×32，单帧 16×32，9 格。idle 0–3 循环、walk 4–7 循环、attack 0–3、death 0–3；没有 hurt 帧 |
| 怪物 | `Dungeon Assets/dungeon_monster_0.dce0ddb8ecfb3e49.png` | 128×32，单帧 16×32，8 格。idle 0–3、move 4–7、attack 0–3、death 4 帧；没有 hurt 帧 |
| 技能弹道 | `Skills/003 - Mage Skills/Skill Anims/Sprite - Fire Ball.16607ed2e8dccbb8.png` | 680×54，单帧 68×9，60 帧。备选 `Sprite - Spark`（63×32，5 帧） |
| 普攻特效 | `Particles/Complex/flare/flare_11.f1a9e73929ec7911.png` | 512×512 单图 |
| 瓦片 | `Dungeon Assets/dungeon_tileset.1c96e07bb7dfa2a8.png` | 128×272，单瓦 16×16，8 列 × 17 行；没有预切 |

原项目的 attack 帧与 idle 共用格子，靠武器层旋转表现。本批不做武器层，普攻表现用「前冲 + 瞬态特效精灵」。

**许可**：Dungeon 瓦片是 CC0（0x72 dungeontileset-ii，`Dungeon Assets/! cc0 license.*.txt`）。`dungeon_hero_*`、`dungeon_monster_*`、技能弹道图的许可覆盖没有从文件确认，**入库前需用户确认**（§8）。

### 1.2 落位与做法

- 工程：`demo/combat-test/`（`project.lemon` + `Assets/` + `Scenes/` + `tools/` + `README.md`）。拷 `Templates/tower-defense` 或 `demo/td-test` 的骨架，改 name、guid、entryScene。照 [`demo/td-test`](../../../demo/td-test/README.md) 的「数据-only、不改引擎」路径。
- 瓦片离线切图：Lemon 的瓦片必须一瓦一张 PNG（G2），所以写个切图脚本，从 Dungeon 图集取 ≤ 24 种瓦，连同手写 `.meta` 一起生成。先例：`tools/gen-autotile-assets.mjs`。
- 动画：`.png.meta` 写切片网格，再写 `.clip` / `.ani`（§4.1）。
- 玩法逻辑全用 C# 脚本域（`Assets/Scripts/`）：输入 → 移动与朝向 → 攻击 → 怪物 AI → 刷波 → 受击反馈。
- 命中走原生 `Projectile` 与 `Hit` / `Death` 事件：近战生成一枚短寿命、小速度的弹体，远程生成弹道弹体。
- 怪物做成 prefab，用 `Instantiate.Prefab` 生成（G7）。
- 只拷用到的素材，并在 `THIRD_PARTY.md` 按素材自身的许可登记。

## 2. 验证什么

### 2.1 功能面

逐项在 README 列对照表，照 td-test 的款。

1. tilemap：离线切瓦 → `.tileset` → 画地图 → 渲染 → `solid` 瓦片挡人。
2. 精灵表切片与动画：`.meta` 切片、`.clip` / `.ani`、播放与状态切换（走 / 攻击 / 死亡）。
3. C# 脚本：输入、移动、AI、技能、刷波（`Instantiate.Prefab`）。
4. 命中与伤害：原生 `Projectile`、`Hit` / `Death` 事件。
5. 受击反馈（染色 + 击退）、相机跟随。
6. 无头烟囱：`lemon-editor --smoke --play --frames N` 跑通并输出 `=> OK` 裁决行。
7. 容量上限实测：精灵键表 64 槽、纹理页约 240（G3）。

### 2.2 性能面（只记基线，不设门禁）

| 档 | 怪数 | 地图 | 说明 |
|---|---|---|---|
| S 常态 | 50 | 64×64 | 常态游玩规模。压测 C 目标（≥144 FPS）目前没有对应 bench，本档只作参考 |
| M 中 | 500 | 128×128 | — |
| L 压力 | 2000 | 256×256 | tilemap / 大地图目前没有任何基线 |

每档记录：fps、帧均值、逐系统分解（sim / 渲染提取 / C#）、每帧托管分配、`tier=`。每档跑 3 次取中位数；`tier=` 有降档要注明。本机是 macOS + MoltenVK，数字只作基线，不作达标判定。

## 3. 怎么跑

在 `Lemon/` 根执行。

```bash
cmake --build --preset mac

# 功能：无头烟囱
./build/mac/Editor/lemon-editor --project demo/combat-test \
  --scene "$PWD/demo/combat-test/Scenes/Combat.scene" --smoke --play --frames 600 --no-reopen

# 性能：三档各跑 3 次（LEMON_COMBAT_SCALE 为本批拟定，S / M / L）
LEMON_COMBAT_SCALE=S ./build/mac/Editor/lemon-editor --project demo/combat-test \
  --scene "$PWD/demo/combat-test/Scenes/Combat.scene" --bench-scene --frames 900

# 画面：截图自查
./build/mac/Engine/Entry/lemon-game --project demo/combat-test --frames 120 --screenshot /tmp/combat.png
```

## 4. 核实结果

### 4.1 已确认（2026-11-26，读码）

- **切片**：`<图>.png.meta` 写 `"importer":{"slice":"grid","cell":[w,h],"frames":[cols,rows]}`，行优先连号。证据：`Editor/Panels/AnimationPanel.cpp`、`Engine/Assets/PlayCaches.cpp`。
- **动画**：`.clip` 是 JSON（`fps`、`loop`、`frames[{sheet, cell}]`，全片统一 fps），`.ani` 把段名映射到 clip，`.controller` 是可选状态机。C# 用 `Anim.Play / Queue / CrossFade / IsFinished`。证据：`Engine/Assets/AnimAsset.h`、`Engine/Scripting/dotnet/Lemon.SDK/Anim.cs`。
- **挂脚本**：`.scene` 实体写 `"scripts":[{"class":"X"}]`，类在 `GameMain.Configure` 里 `Behaviours.Register<T>()`。模仿对象：`demo/td-test/Assets/Scripts/GameMain.cs`、`TdFlow.cs`，`Templates/vs-survivor/Assets/Scripts/PlayerMovement.cs`。
- **输入**：`Input.Axis`、`Input.GetButton`；攻击 = Space，Confirm = R。只有按住态，没有鼠标坐标，键位硬编码。
- **tilemap**：`.tileset`（`cell`、`tiles[{sprite, solid}]`）；`.scene` 顶层 `tilemap:{w,h,cell,tileset,tiles}`，tiles 是 RLE。一场景一张、单层，上限 1024×1024 格。`solid:true` 挡带 `Velocity` 的实体，直接写位置不撞墙。证据：`Engine/Assets/TilesetAsset.h`、`Engine/ECS/Tilemap.h`、`Engine/Systems/Systems.cpp`。
- **命中**：原生 `Projectile`（`hitRadius` 圆，命中敌对 team 且带 `Health` 的目标）发 `Hit` / `Death` 事件；`Hazard` 是圆形持续伤害区。默认 team：0 玩家、1 怪、2 中立、3 玩家弹。
- **相机**：自动刚性跟随，目标优先级是 tag `Camera`、`Player`、首个脚本实体。证据：`Engine/Renderer/CameraFollow.cpp`。
- **工程**：`.meta` 由编辑器打开或 Rescan 时自动补 GUID；要被 `.tileset`、`.scene`、C# 引用的 GUID 需离线手写 `.meta`。数据-only 工程不进 CMake；DLL 由编辑器编译到 `.lemon/bin/`，改 `.cs` 自动热重载。

### 4.2 开工时仍需核实（都是小问题）

1. 精灵水平翻转的接口（素材靠左右镜像朝向）。
2. 怪物的 `Projectile` 能否命中玩家（team 1 → 0 的敌对关系）。不能就由脚本按距离直接扣玩家 `Health`。
3. 用短寿命、小速度的 `Projectile` 做近战挥击是否可靠。不可靠就退回脚本按距离自算。
4. 相机缩放倍率怎么设。取整数倍，避开 Linear 采样糊（G6）。
5. attack 帧与 idle 共用格子（§1.1）需实看确认。

任一项与预期不符就记入缺口清单，本批不改引擎。脚本能绕的用脚本绕，并注明。

### 4.3 读码已见的引擎缺口

待 Demo 实测确认。本批只记录，不修。

| # | 缺口与证据 | 对 Demo 的影响 | 本批处理 |
|---|---|---|---|
| G1 | 没有受击闪白：着色器只有乘法 tint（`Engine/Renderer/Shaders/sprite.frag`） | 受击反馈 | 染色闪红 + 缩放 |
| G2 | 瓦片必须一瓦一张 PNG，不能引用切片格子（`Engine/Assets/TilesetAsset.h`） | Dungeon 图集要离线切图 | 写切图脚本 |
| G3 | 精灵键表只有 64 槽，超出静默丢弃；纹理页上限约 240（`Engine/Renderer/Renderable.h`、`RHI.h`）。未实测 | 瓦种类必须很少 | 只取 ≤ 24 种瓦，顺带实测上限 |
| G4 | C# 没有碰撞查询（Overlap / Raycast / Find），`SpatialHash` 只给 C++ 用（`Lemon.SDK/Physics.cs`） | 近战命中 | 走 `Projectile`，或脚本自算 |
| G5 | 不同纹理之间不能按 Y 插序，排序是 layer、tier、批哈希、order（`Engine/Renderer/Renderable.cpp`） | 玩家与怪重叠时前后关系不对 | 不做，只记录。对 ARPG 品类是硬需求 |
| G6 | 精灵与瓦片写死 Linear 采样，`pixelPerfect` 未启用（`Engine/Renderer/SceneExtractor.cpp`） | 像素风非整数缩放会糊 | 整数倍缩放 |
| G7 | 原生工厂出生的实体不解析 `scripts[]`（`Engine/Assets/PrefabCache.h`） | 带脚本的怪 | 用 `Instantiate.Prefab` |
| G8 | 粒子系统 C# 无 API | 技能特效 | 瞬态 sprite + `Tween` |
| G9 | 相机没有平滑、边界、震屏，C# 无 API | — | 不做 |

另有手册与代码不一致 2 处，一并记入缺口清单：`docs/Manual/02-getting-started.md` 仍写 `Game/`，实际脚本目录是 `Assets/Scripts/`；`docs/Manual/07-assets.md` 列了不存在的 particles 与 `.asset` 类型。

## 5. 顺序

1. 素材准备：切瓦（≤ 24 种）并生成 `.meta`，拷角色、怪、弹道、特效图，写 `.clip` / `.ani`；登记 `THIRD_PARTY.md`。
2. 建工程、tilemap 场景、玩家移动与朝向。
3. 普攻与技能、命中与伤害。
4. 怪物 prefab、AI、刷波、死亡。
5. 烟囱裁决行、README 对照表。
6. 三档性能基线写 DevLog，缺口清单（§4.3 + 实测）成文。

## 6. 出口判据

- [x] 烟囱跑通并输出 `=> OK` 裁决行（三档 `[combat] ready/smoke … => OK` + `editor-smoke PASS`，rc=0）
- [ ] 真人走查：移动、普攻、技能、怪物追击、受击反馈、死亡、刷波都正常（用户窗口）
- [x] 三档基线数字进 DevLog
- [x] 缺口清单（功能 + 性能）成文，每条写清复现方式（README §缺口清单）

## 7. 不做

第二种怪、范围技能、血条、伤害数字、音效、UI、武器层、Y 排序、粒子、进回归链、设门禁、改引擎。发现引擎问题只记录，修复另立批次。
（2026-11-27 追记的 Fire Orbit 为用户后续点名新增，不在此限。）

## 8. 待用户

- 开工令。
- 素材许可：`dungeon_hero_*`、`dungeon_monster_*`（已确认 CC0）与技能图
  `sword/hit/orb`（`trail` 未入最终包；TestDemo 内无独立许可文件，**未确认**）需你拍板；
  未确认前不对外分发这些图。
- 真人走查窗口。
