# combat-test —— M9 插队批 q2 战斗场景验证 Demo

**不是游戏**，是 Lemon 功能面的最小战斗闭环验证 + tilemap / 大地图 / 常态游玩档性能基线采集载体。
数据-only 工程（照 [`demo/td-test`](../td-test/README.md) 路径，不改引擎）：玩法逻辑全部在
`Assets/Scripts/` 的 C# 脚本域，tilemap 由 [`tools/gen-project.py`](tools/gen-project.py)
参数化生成（三档尺寸），素材从 TestDemo 拷最小集。

> **2026-11-26 二轮视觉对齐（用户走查反馈）**：① 地块从 Dungeon 砖墙改为 TestDemo
> **Overworld Grass 草地**（与原作截图同款）+ 石墙障碍；② 角色视觉放大 **2×**；
> ③ 飞剑改为**纯白**（原 PNG 是黑剑透明底，按 alpha 导出白剑）；④ CD 从 30s 降到 **3s**；
> ⑤ 怪数上调为 **150 / 600 / 2400** 且集中刷在视口内；玩家 HP 300、怪单伤 5（怪海下仍能演示技能）。
> **三轮修正（拖尾）**：源 `lines_6` 是竖向柔光条，改为旋转到剑飞行方向 + 剑身后偏置 +
> 12 帧亮青淡出（原为未旋转的暗蓝方块）；截图 `/tmp/combat-trail-fix.png`。
> **四轮修正（刷怪/翻转）**：① 原来一次性刷完很快被飞剑清空 → 改为**每 5 秒一波、
> 50/100/200/400… 递增，累计到 1000 停刷**；② 玩家左右翻转阈值 bug（±1 朝向却判 `< -1`）
> 已修，运行时验证 `facing=-1 flags=5`（flags bit0 = flipX）。
> **五轮修正（飞剑数量）**：不再固定 36 把，改为**场上活怪数 ÷ 2**（100→50、1000→500），
> 全周 `360°/剑数` 均分；实测 `alive=50 → 25`、`alive=135 → 67`。
> **六轮修正（性能优化）**：500 剑卡顿源于「每剑两次全表扫描」+ 每剑点光/脚本/拖尾。
> 改为 **两个 IForEachSystem + 本地空间网格**（O(怪+剑)），命中/重复伤害/寿命交给引擎
> 原生 `Hazard` + `Projectile`（SpatialHash），剑无脚本无点光，拖尾由 Tween 引擎侧淡出。
> 1000 怪/500 剑实测：帧 12.20ms/82fps → **4.31ms/232fps**，CSharpBatch 6.37ms(max 28.5)
> → **0.19ms(max 0.52)**；900 帧三档 S **1.67ms/597fps**、M **2.36ms/423fps**、L **4.22ms/237fps**。详见 DevLog §12。
> **七轮修正（拖尾/电光回归）**：六轮删光每剑点光后拖尾过稀。现改为
> ① `SwordDriveSystem` 每帧固定 **12 条拖尾**预算（低剑数连续可见、高剑数不爆炸），
> 亮青 alpha 255 + 0.3s `Tween.Alpha` 淡出；② 每波前 **32 把剑挂点光**（引擎
> `lightBudget=64`，两波共存刚好用满），其余剑**烘焙青色光晕进 sprite**（零额外实体）。
> 截图 `/tmp/combat-glow2.png`。详见 DevLog §13。
> **八轮修正（视觉一致性）**：七轮只给每波前 32 把剑挂点光 + 拖尾按帧预算分配，
> 导致「有的剑有青光束/青晕、有的只有白剑」。现把**白刃 + 青色光束 + 青晕全部烘焙
> 进 `sword.png`**（画布 768→1024，左侧渐隐光束），并移除所有点光/拖尾实体——
> 每把剑视觉逐位一致，且更省。截图 `/tmp/combat-baked.png`。详见 DevLog §14。
> **九轮修正（贴近原作光束）**：对图一/图二发现烘焙光束只有 18px（剑身 54px）、太短太糊；
> 画布 1024→**1668px**（左侧光束 900px ≈ 剑长），alpha `255×t^1.5`、纵向 `1−1.5·dy`
> 收成细亮青光束。截图 `/tmp/combat-beam-crisp.png`。详见 DevLog §15。
> **十轮修正（光晕/粒子）**：用户对比原版后发现细光束仍缺光晕与粒子。生成器改为
> **三层**：宽软青色光晕（高斯 12 / alpha×190）+ 细亮核心 + **200 颗确定性青白粒子
> 斑点**，并把 `SwordScale` 0.07→0.11（剑身 ~84px、光束 ~99px，接近原版比例）。
> 截图 `/tmp/combat-beam-particles2.png`。详见 DevLog §16。
> **十一轮修正（轨迹弧度）**：核对原版 `Trigger_Tracker`：它是在**施法者 10 tile 内随机选敌**
> 并以 180°/s ±90° 转向，所以剑会拐向不同目标画出弧线；本版之前用「最近目标」→ 直来直去。
> 改为 `(目标id × 剑id)` 哈希打分的**确定性伪随机选敌**（同样的 160px/180°/s 参数，零 RNG），
> 轨迹已呈弧线/交织。截图 `/tmp/combat-curve.png`。详见 DevLog §17。
> **十二轮（容量上调，用户拍板）**：怪上限 1000 → **5000**，飞剑改为**每次固定 500 把**
> （不再按活怪一半）；齐射分批 30→20/帧、命中闪红 1/4 抽样以控事件尖刺。
> 满 5000 怪 + 500 剑 2400 帧实测约 **5.5ms/181fps**（本机有并行负载时读数会抬高）。
> **十三轮（波次重排，用户拍板）**：改为 **20 波 × 每波 5000 只 / 每 15 秒一波**
> （累计 100000 只，约 5 分钟刷完），5000 只按 50/帧分批（≈1.7s）；飞剑仍每次 500 把。
> 烟囱 `spawned=5000 waves=1 => OK`；1200 帧覆盖前两波实测约 7.8ms/128fps。
> **十四轮（最终波次 + Fx）**：每波 **10000 只、10s 一波**（20 波累计 200000），
> 加掉血飘字 `Fx.Text("30")` 与血条 `Fx.Bar`（命中 1/8 抽样、玩家血条常驻）。
> 烟囱 `spawned=10000 => OK`，10000 怪实测 9.35ms/107fps。截图 `/tmp/combat-hp-fx.png`。
> **卡顿排查（15 轮）**：偶发掉到 30fps 的根因 = ① 近战每 42 帧扫描累计 20 万怪全表
> （已改用空间网格近邻）；② 500 剑齐射批量击杀的销毁集中到下一帧
> （已改隐藏尸体 + ≤100/帧分批销毁）；③ 波峰/齐射固有叠加；④ 外部 headless Chrome
> 争用导致 present 停顿（非本 Demo）。探针日志保留。详见 DevLog §21。
> **十六轮（环身火球，用户新技能）**：新增 **P = Fire Orbit**——8 颗火球绕玩家 **90px** 半径、
> **240°/s** 匀速旋转，持续 **8s** / CD **10s**；每颗火球由原生 `Hazard` 每 **0.25s** 对半径
> **16px** 内怪造成 **15 伤**（与飞剑 30 区分统计）。素材取 TestDemo `300 - Fire Ball`
> 的 60 帧弹道条，生成器把彗头重排到 **128×48** 大格中心并烘焙橙光晕/白热核心，
> 使彗头与判定同点；实现 = 一个 `OrbitDriveSystem` 批量遍历 + `Projectile.Lifetime` 回收，
> 零逐火球脚本。烟囱新增 `orbCasts/orbHits` 断言；S 档实测
> `orbCasts=1 orbHits=1512 => OK`，截图 `/tmp/combat-orbit-final.png`。
> 实现与验证细节见 [DevLog 2026-11-27](../../docs/DevLog/2026-11-27-combat-test-orbit-skill.md)。
> **十七轮（性能批：怪物批量驱动 + 飘字可见性，用户走查反馈）**：实报"怪一出来 FPS 就掉"。
> 定位 = 每只怪挂 `MobBrain`（1 万怪 × 每帧 4~6 次 C#↔C++ 组件读写）→ `CSharpBatch`
> avg 2.12ms / max 41ms，`DestroyCommit` max 65ms；`Separation` 默认 10 邻居 max 47ms。
> 修复：① 怪物 AI 全量迁 `MobDriveSystem`（`IForEachSystem`：追击/停步/动画段/
> 近战伤害逐帧累计）+ `MobSpriteSystem`（flip），`MobBrain` 退役；② 剑网格填充并入
> MobDrive（退役 `MobGridSystem` 全量遍历），容量 2 万 → 21 万，网格每帧由
> `CombatDirector.Update` 保底复位；③ `Physics.Separation(maxNeighbors/densityCap=4)`；
> ④ 死亡改事件/近战入口登记 + 30±id 帧动画队列（退役逐怪计时）。
> 伤害飘字：1/4 抽样 + 每帧 16 条预算 + `FxStyle.Pop` + 暖黄(飞剑)/橙(火球)分色 +
> 抬到怪物头顶；玩家受击聚合为每帧一条 `-N`（溢出伤害按实际扣血显示）。
> 同一 `--bench-scene --frames 12500`：avg **9.30 → 6.3~6.5ms / 107 → 153~160fps**（两次复跑），
> CSharpBatch avg **2.12 → 1.6ms**，Separation **1.02 → 0.35ms**，DestroyCommit
> **0.75 → 0.003ms**，>25ms 尖刺 **87 → 6~7**；`lemon-game --frames 3600` **76.4 → 153~154fps**，
> 全程无 quality downgrade。截图 `/tmp/combat-dmg-final.png`（可见满屏 "30"/"15" 飘字）。
> 飘字预算可用 `LEMON_COMBAT_FX_PER_FRAME` 调（默认 16，0 = 关，128 = 密集压测）。
> 详见 [DevLog 2026-11-27 性能批](../../docs/DevLog/2026-11-27-combat-test-perf-damage-text.md)。
> **十八轮（50k 容量测量，引擎改动前置）**：新增 `LEMON_COMBAT_ACTIVE=N`（CombatL 中心
> 3840px 方区均匀刷 N 只、无波次/技能、玩家站桩 1e9 HP）与 `LEMON_COMBAT_FREEZE=1`
> （静态 A/B：不挂 Velocity + 跳过 MobDrive/MobSprite + 关分离）。实测：
> **50k 静态铺开 16.73ms/60fps**（引擎 floor：CSharpBatch 3.2 / scene 7.6 / SpatialHash 1.8 /
> Animator 1.0）；**50k 活跃收敛 40.73ms/25fps**（Separation 19.2 / CSharpBatch 5.5 /
> scene 10.0）；`lemon-game` 18.1fps。启动窗 8ms 的 ScriptEventDispatch = 72,874 个
> 无人订阅的 `AnimFinished`。候选与推荐见 [批文件](../../docs/Plans/M9/2026-11-27-s3-entity-capacity-measure.md)
> / [DevLog](../../docs/DevLog/2026-11-27-entity-capacity-50k-measure.md)。
> **十九轮（E1+E2+E3 引擎批：50k 容量）**：E1 事件订阅掩码（Entry `lemon_events_mask` +
> ScriptHost 对无订阅整批事件跳过 C# 派发，vtable 61 不变）；E3 `Query.With<4..8>`
> （MobDrive 单遍 4 组件，`MobSpriteSystem` 退役）；E2 `Separation.scanBudget` 尾参 +
> `maxNeighbors=0` 真早退。实测：50k 启动 600 帧 **51.2→32.1ms / 20→31fps**
> （ScriptEventDispatch 7.97→**0.002ms**）；50k 收敛 1800 仍 **43ms/23fps**
> （Separation ~20ms 主导；scanBudget 8/32 反而更差，回退默认）；50k 静态 16.97ms/59fps；
> 正常 20 波 smoke + 金回放三档 PASS。E4（原生 AI LOD）/E5（渲染提取）待拍板；
> 详见 [DevLog](../../docs/DevLog/2026-11-27-capacity-e1e3-engine.md)。
> **二十轮（E4a 原生 Swarm，ADR-025 D1–D7 追认）**：新增 `SwarmAgent`（组件 id 37）+
> 原生 `SwarmSystem`（#4.5，并行追击/动画切段/flip/近战聚合；无组件零成本）；正常 20 波
> 与容量档都走 Swarm，`LEMON_COMBAT_MOBDRIVE=1` 回退 C# MobDrive A/B。50k 活跃收敛
> **43.2→36.3ms / 23→28fps**（CSharpBatch **4.8→0.096ms**、Swarm 0.72ms；Separation 19.5
> 与 scene 10 留 E4b/E5）。20 波 `ai=swarm` smoke OK；engine-tests 36,071 / script-tests
> 2,151 / 金回放三档 PASS；vtable 61 不变。详见
> [DevLog](../../docs/DevLog/2026-11-27-capacity-e4a-swarm.md)。
> **二十一轮（E4b 粗格分离，ADR-025 D2）**：`SeparationSystem` 对 `SwarmAgent` 池改走
> 64px 粗格密度 LOD（3×3 格 count/质心，串行统计 + 并行施力；多队/非 soft-collide 场
> 回退 boids）。50k 活跃收敛 **36.3→19.2ms / 28→52fps**（Separation **19.5→2.9ms**；
> scene 9.7 留 E5）。50k 截图堆叠可接受；20 波 smoke 计数随分离位置小幅漂移但门禁全绿；
> engine-tests 36,077 / script-tests 2,151 / 金回放三档 PASS。详见
> [DevLog](../../docs/DevLog/2026-11-27-capacity-e4b-coarse-separation.md)。
> **二十二轮（E5 提取并行，ADR-025 D3）**：`RenderableManager::Extract` 准备段按 256 实体
> chunk 并行（局部键表 + 串行归并；包序与串行逐位同），剔除/计数/scatter 并行（串行
> 前缀保序）；`SetExtractView` 多视口并集粗剔；桶内 order 全同且 seq 单调时跳过稳定排序。
> 50k 活跃收敛 **19.2→15.3ms / 52→65fps**（scene **9.7→6.1ms**；静态 50k 11.2ms/89fps）。
> 正常 20 波 smoke 计数与 E4b 一致；engine-tests 36,085 / script-tests 2,151 / 金回放三档
> PASS / quick 回归 9/9。详见
> [DevLog](../../docs/DevLog/2026-11-27-capacity-e5-extract-parallel.md)。

## 玩法与验证面

- 场景：1 张 tilemap 战斗地图（Overworld 草地 + 石墙，16px 格），边框与柱阵 `solid` 挡人。
- 玩家：WASD/方向键移动、空格普攻（近战）、**R = Flying Sword（忠实移植 TestDemo `104 - Flying Sword`）**、**P = Fire Orbit（环身火球）**；血量 300、受击闪红、死亡后 60 帧复活。
  （`Esc` 与 `P` 共用引擎 bit6；本 Demo 无暂停菜单，故 P 直接作技能键。）
- **Flying Sword 原技能参数**（逐项对齐 `104 - Flying Sword.skill` + `.trigger`）：
  - 环形齐射，**每次固定 500 把**（用户最新拍板），全周 `360°/500 = 0.72°` 均分，
    原点 = 施法者；按 20 把/帧分批孵化避免结构尖刺；
  - 速度 **16 tiles/s = 256 px/s**，寿命 **4s ± 1s**（180–300 帧）；
  - 追踪：施法者周围 **10 tiles = 160 px** 内锁敌，**180°/s ± 90°** 转向；
  - **穿墙 + 穿人**（`onHitWalls/onHitActors: penetrate`），命中半径 **0.25 tile = 4 px**；
  - **重复命中**：同一目标每 **400 ms（24 帧）**可再中一次，剑不因命中销毁；
  - 伤害 = **施法者 Attack × 2 − 目标 Defense**（本 Demo：20×2−10 = 30）；
  - 青色光束 + 剑身青晕**烘焙进 `sword.png`**（生成器把源黑剑转白、左侧加渐隐青光束、
    剑身加高斯青晕）——每把剑完全一致，无逐剑点光/拖尾实体；
  - **没有回旋 / 返回 / 撞墙反弹**——原技能也没有（这些脚本在 TestDemo 中存在但未被该技能引用）。
  - **用户调整**：CD 30s → **3s**（原值属"忠实"，但走查反馈太长）；剑体**纯白**（原作视觉）。
- **Fire Orbit 环身火球（2026-11-27 新增）**：8 颗火球按 `360°/8` 均布在玩家周围
  **90px** 轨道上，以 **240°/s** 匀速旋转（约 0.67 圈/秒），持续 **8s**、CD **10s**；
  每颗火球独立 `Hazard`，每 **0.25s** 对半径 **16px** 内的 team1 造成 **15 伤**
  （共 8 颗，贴脸怪群会被持续扫到）；`Projectile.Lifetime=8s` 到时自动销毁。
  火球视觉 = TestDemo `300 - Fire Ball` 的 60 帧弹道条（30fps loop），生成器重排为
  128×48 格：彗头居中、橙色光晕 + 白热核心烘焙进图，`OrbScale=1.55`。
- **实现架构（E4a 2026-11-27 起）**：怪物默认走原生 `SwarmAgent` + `SwarmSystem`
  （并行追击/停步、walk/attack clip、flip、近战聚合；无组件 = 零成本；v1 单目标）；
  `LEMON_COMBAT_MOBDRIVE=1` 回退 C# `MobDriveSystem`（A/B；顺手填剑网格）。正常 20 波
  另有 `MobGridSystem` 填 C# 剑网格（容量档无剑跳过）；`SwordDriveSystem` 每帧一次遍历做
  近邻转向 + 直写 `Transform2D.Pos` 穿墙（全候选哈希打分）；`OrbitDriveSystem` 每帧一次遍历
  把 8 颗火球绕玩家旋转；命中/400ms 重复伤害由引擎 `Hazard(Dps=75, TickInterval=0.4,
  Radius=4)` 经 SpatialHash 完成，寿命由 `Projectile.Lifetime` 自动回收；齐射按 60 把/帧
  分批孵化，避免单帧结构命令尖刺。
- 怪物：1 种（追击 + 近战，**5 伤 / 60 帧间隔**，批量系统按“每只怪每 60 帧 5 伤”逐帧折算）；
  **20 波 × 10000 只，每 10 秒一波**（累计 200000 只，约 3.3 分钟刷完），
  每波按 50 只/帧孵化（≈3.3s）。血量 40、受击闪红、死亡动画 30±id 帧后分批销毁；
  刷点集中在玩家 40–420px 环带。怪物不再逐怪挂 `LemonBehaviour`（`MobBrain` 退役）——
  1 万怪 × 每帧多次 C#↔C++ 组件读写是 FPS 掉落的根因。
- 朝向：素材仅 1-dir-mirror；玩家按移动轴 `MathF.Sign(axis.X)` 设朝向，
  用 `SpriteRenderer.flags` 的 flipX 位翻面（阈值 `< -0.5`，已修原 `< -1` 的恒假 bug）。
- 无头 autopilot（默认开）：`LEMON_COMBAT_MANUAL=1` 关闭后走真键盘输入；自动移动/普攻/飞剑
  （首卦第 61 帧，之后每 180 帧）与环身火球（首卦第 91 帧，之后每 600 帧），跑完在帧 480 输出裁决行。

## 怎么跑（在 Lemon/ 根）

```bash
cmake --build --preset mac   # 若 build/mac 未最新

# 1) 无头烟囱（期望 [combat] ready … => OK / [combat] smoke … => OK + editor-smoke PASS；
#    S 档 rc=0；M/L 档因环境性 overlay 断言 rc=1（脚本裁决仍 => OK，见 P5））
LEMON_NO_ACTIVATE=1 ./build/mac/Editor/lemon-editor --project demo/combat-test \
  --scene "$PWD/demo/combat-test/Scenes/Combat.scene" --smoke --play --frames 600 --no-reopen

# 2) 三档性能基线（各 3 次取中位数；--scene 必须与 LEMON_COMBAT_SCALE 匹配）
LEMON_NO_ACTIVATE=1 LEMON_COMBAT_SCALE=S ./build/mac/Editor/lemon-editor \
  --project demo/combat-test --scene "$PWD/demo/combat-test/Scenes/Combat.scene" \
  --bench-scene --frames 900 --no-reopen
# M → Scenes/CombatM.scene、LEMON_COMBAT_SCALE=M；L → Scenes/CombatL.scene、…=L

# 3) 独立运行时 + 截图（120 帧可截到白色飞剑齐射 + 环身火球 + 草地怪群）
LEMON_NO_ACTIVATE=1 ./build/mac/Engine/Entry/lemon-game --project demo/combat-test \
  --frames 120 --screenshot /tmp/combat.png

# 4) 飘字预算 A/B（默认 16 条/帧；0 = 关，128 = 密集压测）
LEMON_COMBAT_FX_PER_FRAME=0 ./build/mac/Engine/Entry/lemon-game \
  --project demo/combat-test --frames 360 --screenshot /tmp/combat-nofx.png

# 5) 50k 容量测量（CombatL；静态 A/B 加 LEMON_COMBAT_FREEZE=1）
LEMON_NO_ACTIVATE=1 LEMON_COMBAT_ACTIVE=50000 ./build/mac/Editor/lemon-editor \
  --project demo/combat-test --scene "$PWD/demo/combat-test/Scenes/CombatL.scene" \
  --bench-scene --frames 1800
LEMON_NO_ACTIVATE=1 LEMON_COMBAT_ACTIVE=50000 LEMON_COMBAT_FREEZE=1 \
  ./build/mac/Editor/lemon-editor --project demo/combat-test \
  --scene "$PWD/demo/combat-test/Scenes/CombatL.scene" --bench-scene --frames 1800
```

> 注意：`lemon-game` **不会自动编译脚本**，它读 `.lemon/bin/Game.dll`（由 editor 打开项目时
> 自动生成）。改完 `.cs` 后若直接跑 `lemon-game`，先 `dotnet build … Game.csproj -c Release`
> 并把 `bin/Release/net10.0/Game.dll` 拷到 `.lemon/bin/`，或先打开一次 editor。

三档场景由同一生成器产出，实体配置一致，仅 `tilemap.w/h` 不同：

| 档 | 场景 | 地图 | 刷怪（与档无关） |
|---|---|---|---|
| S 常态 | `Combat.scene` | 64×64 | 20 波 × 10000 只 / 10s，累计 200000 停 |
| M 中 | `CombatM.scene` | 128×128 | 同上 |
| L 压力 | `CombatL.scene` | 256×256 | 同上 |

第 2 波在 f≈630（10s），20 波约 f≈12000（3.3 分钟）；900 帧 bench 窗覆盖第 1 波
（10000 只孵化到 f≈230）。要测满 20 波需 `--frames 12000+`（本批未跑）。

三档现在只差地图尺寸；刷怪节奏统一由用户拍板覆盖原 tier 怪数口径。

实测数字与逐系统分解见
[`docs/DevLog/2026-11-26-m9-q2-combat-scene-validation.md`](../../docs/DevLog/2026-11-26-m9-q2-combat-scene-validation.md)。

## 功能面 ↔ 验证点对照

| 验证点 | 载体/用例 | 机器可验 |
|---|---|---|
| tilemap 画地图 / 渲染 / 碰撞挡人 | 生成器写 RLE（草地 + 石墙柱阵），tileset 石墙 `solid` | `[combat] ready map=…`；`editor-smoke PASS`；截图草地可见 |
| 精灵表切片 / 动画状态切换 | 4 张 sheet `.meta` grid + 12 `.clip` + 3 `.ani` | `[combat] ready swordSprites(sword/trail)`；走/攻/受击/死亡 clip 由 `Anim.Play` 切段；火球 60 帧 loop |
| C# 输入 / 移动 | `Input.Axis` → `Velocity`，引擎 Movement 积分 + 地形钳制 | autopilot 位移；`Input` 真键盘（MANUAL=1） |
| **Flying Sword 500 白剑环射** | `CombatDirector.SpawnFlySwordVolley`（固定 500）+ `SwordDriveSystem` 批量驱动 | `[combat] volley swords=500 step=0.7deg`；`[combat] smoke … swords=1500 swordHits=…`；截图 `/tmp/combat-500-swords.png` |
| **Fire Orbit 8 火球环身** | `PlayerBrain` P → `CombatDirector.SpawnFireOrbit` + `OrbitDriveSystem` + 原生 `Hazard` | `[combat] f=91 fireOrbit orbs=8 r=90 speed=240deg/s life=8s`；`[combat] smoke … orbCasts=1 orbHits=1512 => OK`；截图 `/tmp/combat-orbit-final.png` |
| **追踪 / 穿透 / 重复命中** | `SwordDriveSystem` 自写 `Transform2D.Pos` 绕开地形钳制；原生 `Hazard` 重复拍 | 剑穿墙飞；`swordHits` 随怪数增长 |
| **伤害公式** | `Attack×2−Defense` = 30；怪物 40 血两击必杀 | 击杀数显著（S 档 143） |
| C# AI / 刷波 | `MobDriveSystem`（批量：追击/近战/动画/flip）+ `CombatDirector` / 20 波 × 10000 / 10s | `[combat] ready waves=20x10000 every10s cap=200000`；`[combat] wave=N/20 size=10000 total=…`；`[combat] meleePeak=…`；`[combat] smoke … waves=1 => OK` |
| 掉血飘字 / 血条 | `CombatDirector.PopDamage`（1/4 抽样 + 16 条/帧预算 + Pop 弹跳 + 暖黄/橙分色）+ `Fx.Bar` | 截图 `/tmp/combat-dmgtext3.png` 可见密集 "30"/"15" 飘字；玩家受击 `-N` 红字；Fx 是呈现层，不入回放哈希 |
| 批量生成 / 销毁 | `Instantiate.Spawn` + `AttachScript`（每波 10000 怪 + 每次 500 剑 + 8 火球） | `[combat] wave=1/20 size=10000 total=10000`；bench `alive`；火球 `Lifetime=8s` 自动回收 |
| 受击反馈 | `ColorRGBA` 闪红 5 帧 + 速度归零 | `flashes=…`（每档 smoke 行） |
| 人物视觉 2× | 玩家 scene `Transform2D.scale=[2,2]`；刷怪 `Scale=2` | 截图人物相对草地瓦片更大 |
| 相机跟随 | 场景 Player 实体 `Meta.tag="Player"` → C++ `UpdateCameraFollow` | 启动日志 `游戏相机跟随：Player` |
| 无头烟囱 `=> OK` | `--smoke --play --frames 600` | `[combat] ready … => OK` + `[combat] smoke … => OK` + `editor-smoke PASS`，rc=0 |

## 与 TestDemo 的偏差清单（飞剑专项）

| # | TestDemo 原行为 | 本 Demo | 原因 |
|---|---|---|---|
| D1 | `Trigger_Tracker` 在 10 tile 内**随机**选目标 | 确定性「最近 + id 小者优先」 | Lemon 回放纪律禁用系统随机 |
| D2 | `Trigger_RandomParameters` 时长抖动 ±1000ms 用 `Math.random` | 实体 id 派生确定性抖动（仍 180–300 帧） | 同上 |
| D3 | `angularSpeedDev ±90°` 随机 | 实体 id 派生（仍 90–270°/s） | 同上 |
| D4 | `Handle skill damage` 的闪避/暴击/吸血/威胁/飘字/击杀经验 | 只做 `Attack×2−Defense` + 死亡 | 计划 §7 不做血条/伤害数字/音效/UI |
| D5 | 每剑 `Trigger_PointLight` 全局 patch 渲染器 | `Light2D{Point, 淡蓝, 32px, 0.2}` | 引擎无对应钩子；弱化避免染蓝白剑 |
| D6 | 拖尾 additive 粒子（逐剑发光） | 光束+青晕烘焙进 `sword.png`（1024×128，左侧渐隐青光束 + 白刃高斯青晕）；无独立拖尾实体，逐把一致 | 引擎无 C# 粒子 API / 逐精灵 additive；且独立拖尾预算会造成「有的有光束有的没有」 |
| D7 | 剑 sprite 是黑剑透明底 + `blend:additive`/`light:raw` 渲染成白 | 生成器按 alpha 导出**纯白剑** PNG，tint 白 | Lemon tint 是乘法，黑剑乘白仍黑 |
| D8 | CD 30s / 20 MP | **CD 3s**；MP 系统本 Demo 无 | 用户走查反馈 30s 太长 |
| D9 | 地块为 Overworld 草地（原作截图） | 已切换为 Overworld Grass（原为 Dungeon 砖墙） | 用户走查反馈地块不一致 |
| D10 | 角色相对瓦片更大 | 玩家/怪 `Scale=2` | 用户走查反馈人物太小 |
| D11 | 固定 36 把（10° 步进） | 先动态活怪/2，最终**固定 500 把**、步长 `360°/500` | 用户多轮拍板，最终取固定 500 |
| D12 | `300 - Fire Ball` 是朝目标方向的一次性弹道 | **Fire Orbit**：8 颗火球绕玩家 90px、240°/s、持续 8s / CD 10s；伤害 15/0.25s | 用户 2026-11-27 新技能需求；素材沿用 Fire Ball 弹道图，参数为本 Demo 自定义 |

**没有回旋/返回/反弹**不是偏差：原 `104 - Flying Sword` 没挂
`Trigger_RotateAroundTheCaster` / `Trigger_ReboundOnHitWalls`。

## 缺口清单（功能 + 性能，每条含复现）

1. **无 C# 圆/AABB/射线查询 API**：`NativeApi.cs` 无 query 槽。绕法：剑/近战命中距离自算。
2. **无鼠标世界坐标 / 拾取**：`Input.cs` 只有语义轴 + 7 按钮。绕法：全键盘。
3. **无 C# 相机控制 / 缩放**：`Camera2D` 仅 C++。绕法：Player tag 自动跟随；视觉大小靠 `Scale`。
4. **无内置受击闪白**：`ColorRGBA` 直写 + 5 帧还原（`CombatDirector.Flash`）。
5. **无计时器 / 协程**：`Time.DeltaTime` 累加 + `Time.FrameCount` 时间窗。
6. **素材无独立 hurt 轨 / 无四方向**：复用 attack pose + flipX + 闪红。
7. **无 sprite import CLI**：生成器写 `.meta` grid。
8. **tilemap 对 C# 只读**（ADR-021）：生成期写 RLE 到 `.scene`。
9. **`--bench-scene` 不输出 `tier=`/托管分配**：脚本侧自采；tier 按日志无降档推定。
10. **一个场景一张固定尺寸 tilemap**：三档三场景，`LEMON_COMBAT_SCALE` 与 `--scene` 必须配对。
11. **剑穿墙靠直写 `Transform2D.Pos`**：带 `Velocity` 会被 `MovementSystem` 地形钳制。
12. **`lemon-game` 不自动编译脚本**：读 `.lemon/bin/Game.dll`，改 `.cs` 后需手动同步（见"怎么跑"注）。

性能面：P1 tier 字段缺失；P2 GC 实测（齐射期有分配）；P3 L 档 chunk 烘焙被 240 帧预热覆盖；
P4 数字含 present/acquire，只作基线不作判定；
**P5** 引擎通用 smoke 的 `overlay-visible grid≥8000` 断言随视口/实体密度波动——M/L 档进程
rc=1 但脚本 `=> OK` 仍打印（同 td-test 已知环境项，非功能失败）。复现：`--smoke --play
--frames 600` 配 `CombatM/L.scene`，日志 `overlay-visible: grid=4897/5417(≥8000) … => FAIL`。
~~**P6** 1000 怪上限超出 900 帧 bench 窗~~ → 已销账：另跑长帧 bench。现 20 波 × 10000，
第 2 波在 f≈630，900 帧窗覆盖第 1 波；满 20 波需 `--frames 12000+`（本批未跑）。
本机并行负载大（load 9 / 19 个 headless Chrome 进程）时读数会显著抬高，
已在 DevLog 标注并取多次无争用值。仍不宣称达成 10k 怪 + 30k 弹幕目标。

## 素材来源与许可

| 本项目文件 | 源 | 许可 |
|---|---|---|
| `Assets/player.png` / `mob.png` | TestDemo `Dungeon Assets/dungeon_hero_3…png` / `dungeon_monster_0…png` | CC0（0x72 Dungeon Tileset II） |
| `Assets/floor.png` / `wall.png` | TestDemo `Scenes/Tilesets/Overworld Tileset Grass…png` 抠 (1,2)/(10,2) | CC0（源内 `_cc0…txt`） |
| `Assets/sword.png` | TestDemo `Skills/001 - Warrior Skills/…/Sprite - Sword…png`（768×128）→ 生成器导出为 **1668×128**：**白刃 + 左侧 900px 细亮青光束 + 高斯青晕** | TestDemo 工程内，**许可待用户确认** |
| `Assets/hit.png` | TestDemo `Skills/005 - Monster Skills/…/Sprite - Spark Hit…png`（224×32×7） | TestDemo 工程内，**许可待用户确认** |
| `Assets/orb.png` | TestDemo `Skills/003 - Mage Skills/…/Sprite - Fire Ball…png`（680×54，60 帧 × 68×9）→ 生成器重排为 **1280×288**（60 帧 × 128×48）：彗头居中 + 橙光晕 + 白热核心 | TestDemo 工程内，**许可待用户确认** |

yami 的 MIT 只覆盖编辑器代码，不自动覆盖工程内第三方美术。技能图（`sword/hit/orb`）在
TestDemo 内无独立许可文件，按"未确认"登记，确认前不对外分发。

## 重生成

```bash
python3 -I demo/combat-test/tools/gen-project.py
dotnet build demo/combat-test/Assets/Scripts/Game.csproj -c Release
cp demo/combat-test/Assets/Scripts/bin/Release/net10.0/Game.dll demo/combat-test/.lemon/bin/Game.dll
```

生成器只写数据文件（PNG/.meta/.clip/.ani/.tileset/.scene/project.lemon），重复运行逐字节一致；
`.cs` 源码与 `Game.csproj` 不由生成器覆盖。`bin/` `obj/` `.lemon/` 均在 `.gitignore` 内，不入库。
