# battle-test —— 六万同屏大规模战役性能场（M9 S6）

数据型示例工程：**红蓝各 3 万单位同屏对冲 + 7 个技能 + 受击闪红 + 地面血迹**，用来测接近真实战役负载时引擎的真实帧率、找出第一面墙。只建场与测量，**不改引擎**（`Engine/` 零 diff）。

- 规格与决策：[批文件 S6](../../docs/Plans/M9/2026-11-30-s6-battle-skills-bench.md) · 实测数据：[DevLog](../../docs/DevLog/2026-11-30-s6-battle-skills-bench.md)。
- 与 `svr-test` 的 `Battle.scene`（行军 + 低射速对射的单一场景）并存：那边的脚本与场景一行未动，留作同会话对照。
- 为什么是新工程而不是往 `svr-test` 里加：引擎里每个 PNG 占一个纹理页且打开时全量加载，`svr-test` 已有 249 张（`lemon-game` 运行时上限 243、编辑器只剩 4 个空位），加不进"几种怪 + 一堆特效"。本工程的素材重打包成 6 张图集。

## 素材来源与许可

全部取自 `/Users/ngcin/GameProjects/Games/TestDemo`（yami RPG 工程），由 `tools/gen-project.py` 重打包：

| 产物 | 来源 | 许可口径 |
|---|---|---|
| `Assets/units.png`（11 种单位） | `Dungeon Assets/dungeon_monster_{0,1,2,4,5,9}`、`dungeon_hero_{0,3,4,6,7}` | 0x72 DungeonTileset II，CC0 |
| `Assets/fx_blood.png`（16 形血迹） | `Particles/Basic/ding blood/dingbats-*` | 归入 kronbits Particle Pack（CC0）；`dingbats` 的归属未单独核实 |
| `Assets/fx_zones.png`、`fx_proj.png` 的粒子格 | `Particles/`（fire / smoke2 / target / spiral / magic_particles / muzzle_flash / energyball） | kronbits Particle Pack，CC0 |
| `fx_proj.png` 的 Spark / Fire Ball / Burn / Sword 格、`Assets/fx_hit.png` | `Skills/*/Skill Anims/Sprite - *` | TestDemo 的 `More_Assets` 把它们列在 "Sprites(Free)"，**不是标准许可**——沿用 `combat-test` 的先例，仓库内测试用；对外分发前须用户确认 |
| `Assets/bullet.png` | 拷自 `demo/svr-test/Assets/bullet.png` | 同源 |

## 目录

```
demo/battle-test/
  project.lemon               entryScene = Scenes/BattleSkills.scene
  Scenes/BattleSkills.scene   逐单位模式：单实体场景，挂 BattleSkills 导演
  Scenes/BattleSquad.scene    编队代理模式：单实体场景，挂 SquadBattle 导演（600 队 × 100 视觉兵）
  Prefabs/Bullet.prefab       普攻子弹（伤害 8 / 速 320 / 判定 6）
  Prefabs/SquadRed|Blue.prefab 编队 prefab（1 根 + 100 成员子树；队伍色烘进 SpriteRenderer）
  Assets/*.png                6 张图集：units / fx_blood / fx_zones / fx_proj / fx_hit / bullet
  Assets/Animations/          41 个 clip（11 行走 / 16 血迹 / 火焰与烟雾循环 / 弹体 / 受击火花）
  Assets/Scripts/
    GameMain.cs               入口（必须全局命名空间）；仅 FLASH=batch 时注册批量闪红系统
    BattleConfig.cs           LEMON_BSK_* 开关、常量、玩法随机流与表现层随机流
    BattleSkills.cs           逐单位导演：播种 / 兵力保持 / 施法者 / 技能调度 / 抽样普查 / 裁决行 / HUD
    BattleCasts.cs            7 个技能的实体搭建（全部原生件：Hazard / Projectile / Velocity / Animator2D）
    BattleFx.cs               逐单位模式受击闪红（list / naive / batch）、血迹环形池、火花、飘字、命中分类
    SquadBattle.cs            编队代理导演：播种 / 齐射 / 阵亡 / 补充 / 推进 / 有机阵型 / 渐进伤亡 / 技能调度 / 裁决行
    SquadFx.cs                编队模式受击闪红（抽样成员）、血迹环形池、火花、飘字、命中分类
    BattleAssetIds.g.cs       资产 GUID 单源（生成物，勿手改）
  tools/gen-project.py        素材与工程文件生成器（重跑逐字节一致）
  tools/bench.sh              基准跑法（BSK_SCENE 选场景）
```

## 重新生成资产

```bash
cd <Lemon 根>
python3 -I demo/battle-test/tools/gen-project.py            # 缺省源 = TestDemo/Assets，可用 argv[1] 覆盖
```

生成器只读 TestDemo，只在 `demo/battle-test/` 内写；源文件按"去掉哈希的文件名"精确定位，拿不到就报错退出。生成物全部入库，平时不需要重跑。

## 跑法

```bash
cd <Lemon 根> && cmake --preset mac && cmake --build --preset mac
# 用编辑器打开一次工程（刷新 .lemon/manifest.json 并编译脚本）
LEMON_NO_ACTIVATE=1 ./build/mac/Editor/lemon-editor --project "$PWD/demo/battle-test" --frames 60

# 逐系统分解（预热 240 帧 + 测量窗；默认 1800 帧）
demo/battle-test/tools/bench.sh editor R2 LEMON_BSK_SKILLS=typical LEMON_BSK_FIRE=2
# 单视口端到端 fps + 截图
demo/battle-test/tools/bench.sh game    R2 LEMON_BSK_SKILLS=typical LEMON_BSK_FIRE=2
```

`bench.sh` 每次只跑一个配置，原始输出落 `build/bsk-bench/<标签>-<时间>.log`；机器上有别的 `lemon-editor` / `lemon-game` 进程时直接拒跑（回归脚本启动会杀掉带 `--bench` / `--frames` 的进程，并行负载也会污染读数）。`BSK_FRAMES`（默认 1800）、`BSK_OUT`、`BSK_LEMON_ROOT` 可改。

## 两种模式

| 场景 | 模式 | 逻辑实体 | 用途 |
|---|---|---|---|
| `Scenes/BattleSkills.scene` | 逐单位 | 6 万个独立单位（Health / Shooter / 分离 / 命中） | 个体模拟的真实成本（typical 2s ≈ 10fps） |
| `Scenes/BattleSquad.scene` | 编队代理 | 600 队 × 100 名视觉成员，伤害 / 死亡 / 索敌按队结算 | 降维路线 A/B（typical 2s ≈ 49fps 编辑器 / 66fps game） |

squad 跑法：

```bash
BSK_SCENE=Scenes/BattleSquad.scene demo/battle-test/tools/bench.sh editor squad-typical LEMON_BSK_SKILLS=typical LEMON_BSK_FIRE=2
BSK_SCENE=Scenes/BattleSquad.scene demo/battle-test/tools/bench.sh game   squad-typical LEMON_BSK_SKILLS=typical LEMON_BSK_FIRE=2
```

- 开局两军从中线后 200px 处向中线推进（约 2.2s 接敌）；成员通过 Hierarchy 跟随队根，零逐成员成本。
- 阵型 = 3 种有机模板（散兵 / 砖缝 / 楔形）+ 抖动；成员动画相位与速度去同步；成员显形数 ∝ 队 HP（渐进伤亡），阵亡 / 补员按 6 个/帧渐进显形；队根有低频摆动与前排推挤。
- 裁决行多 `mode=squad` 前缀与 `visible / visibleMin`：实际显形成员数稳态约 3.7–4.3 万（渐进伤亡的代价），不是恒 6 万；`members` 仍是"队 × 100"。
- squad 模式**没有物理子弹**（齐射由脚本结算，这也是省下来的大头），所以没有弹道曳光；技能投射物 / 区域 / 闪红 / 血迹照常。
- 数据与结论：[squad A/B DevLog](../../docs/DevLog/2026-12-01-squad-proxy-ab.md)。

## 开关（环境变量，前缀 `LEMON_BSK_`）

| 变量 | 取值 | 默认 |
|---|---|---|
| `PER_SIDE` | 1000–60000 | 30000 |
| `FIRE` | 普攻间隔秒 | 2 |
| `SKILLS` | `off` / `typical`（常驻 10 区域 + 技能）/ `extreme`（另加每 6 秒同帧连放 30 个火墙） | `typical` |
| `ZONES` / `BURST` / `BURST_PERIOD` | 常驻区域数 / 连放数 / 周期帧 | 10 / 30 / 360 |
| `SYNC_TICK` | 1 = 区域 tick 同相（同帧齐爆的最坏情况） | 0 |
| `FLASH` | `off` / `list`（事件驱动 + 到期桶）/ `naive`（逐事件读改写）/ `batch`（批量系统直写） | `list` |
| `FX` | 0 关血迹 / 火花 / 飘字 | 1 |
| `FRAMES` | 总帧数（`bench.sh` 自动传） | 1800 |
| `SEPR` | 分离半径 | 12 |
| `SEED` | 玩法流种子（换一条战场轨迹） | `0x9E3779B97F4A7C15` |
| `SQUAD_MEMBERS` | squad 模式每队成员数（10–500） | 100 |
| `SQUAD_HP` | squad 模式每队血量（10–5000；90 ≈ 阵亡 50 队/s） | 90 |

## 读数口径

- **裁决行** `[bsk] verdict … => WORKLOAD OK|FAIL(原因)`：只判负载是否真的发生（每秒命中量、兵力是否保持、同屏占比、极限档是否真连放），**不判帧率**。`--bench-scene` 自身退出码恒 0。
- `lemon-editor --bench-scene`：帧八段 + sim 逐系统 avg/max + 尖刺帧（>25 ms）计数；注意它是**双视口**（Scene + Game）绘制，而且最重帧里可能混着编辑器壳自身的卡顿（事件泵 / 呈现段）——看引擎要看 sim 段的最大值。
- `lemon-game --frames`：单视口，只出总帧率（含启动帧，无预热）。
- 存档键 `bsk.steps / bsk.red / bsk.blue / bsk.onscreen / bsk.hitsPerSec`（每 30 帧写一次）。
- 同一配置在两个宿主下裁决行逐位相同（模拟确定）；`aliveEst` / `onscreenMinEst` / `onscreenFracMin` 是抽样估算（每 30 帧取 2,048 个单位），其余计数是精确值。
- 相邻配置之间总帧时间差小于约 10% 时会被环境噪声淹没：A/B 归因看逐系统计时，总帧时间要交错多轮取中位。

## 已知边界

- 视野固定 1280×720 世界单位（C# 无相机 API），"同屏"靠布阵几何保证（每边 180 行 × 167 列，间距 3.8 × 4 px，单位缩放 0.25）。
- 开关血迹 / 火花 / 飘字会得到另一条战场轨迹（特效实体改变单位创建顺序，而命中谁取决于候选顺序）；要严格比较请用 `LEMON_BSK_SEED` 换种子多次重复。
- 极限档一波 30 个区域同帧落下会瞬间打掉上万单位，兵力下探到六成左右再由补充兵拉回——裁决行对极限档的兵力下限是 50%。
- 未覆盖：近战单位（`SwarmAgent` v1 单目标，不适配军团对冲）、追踪弹（原生未实现）、死亡动画 / 尸体。
- 自动质量降档（`quality downgrade -> Low`）在本场景会触发，但场景没有灯光与后处理，对读数影响可忽略。
