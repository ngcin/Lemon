# 批⑤ —— FlowField：4 邻域积分场 + 双线性采样 + 摊销重建 + bench-td-flow

Status: done ✅（2026-11-10 机器面收批——T1–T12 全勾销；门禁见 §5/§8；实现详情 [DevLog](../../DevLog/2026-11-10-m9-b5-flowfield.md)）

> 主题：把 `NavigationSystem` #5 占位填成**流场真实现**——NavField 派生缓存
> （4 邻域 BFS 积分场 + 每格方向）、`FlowFollower`/`NavGoal`/`NavBlocker` 三组件
> （id 34–36）、双线性采样写 Velocity、变更触发 + ≤4 次/秒摊销重建、
> **bench-td-flow 千怪 ≤2ms**；编辑器流场箭头 overlay 随批④ 挂起项点亮。
> 设计权威 = [ADR-021 D2/D3/D4/S3](../../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md) +
> [03 §7/§14](../../EngineDesign/03-ECS-Runtime.md) + [M9.md 批⑤](./M9.md)。
> 出口判据（M9.md 批⑤ 行）：**bench-td-flow 千怪 ≤2ms（D4 口径，双线程档）；
> 孪生世界锁步单测（重建确定性）；墙边采样夹具（双线性合成不得指穿墙）；
> 无流场早退 = 金回放零重录；摊销 ≤4 次/秒**。
> 基线（批④ 后）：回归 full **31 步** / engine-tests **35,786**（绊线 **35,750**）/
> script-tests **2,069** / vtable **63** / ctest 4/4 / 金回放三档零重录 /
> 组件 id 至 33 / 系统 21。

## 0. 范围与非目标

- **本批做**：NavField 数据面与纯建场/采样逻辑、三组件登记、NavigationSystem 真
  实现、摊销重建、千怪压测、流场箭头 overlay（批④ 挂起项）。
- **不做**：A*、FindPath 三态、IsReachable 假设阻挡（⑥）；SDK `Lemon.Nav` 面
  （⑥，vtable 本批不动）；8 邻域/加权地形代价（ADR Non-goals）；运行时改图 API；
  NavBlocker 的 FIELD_RT 入档口径定案（⑥）；TD 摆塔消费（⑦）。
- **零重录结构性保证**：无 tilemap / 无 FlowFollower / 无 NavGoal 的既有场景，
  NavigationSystem 在取 Tilemap 指针后即早退（每 tick 一次判、每实体零成本）；
  新增组件空池**不入哈希名流**（D-⑤e，ComponentMeta.hashWhenEmpty=false）——
  否则登记组件名本身会让全部场景哈希漂移（见 §7 风险①）。

## 1. T0 前置核对（2026-11-09，证据行号）

| # | 核对项 | 结果 |
|---|---|---|
| 1 | #5 占位 | `NavigationSystem::Tick`（Systems.cpp:702 空实现）；注册序 #5（Systems.cpp:1687）；`ResolveOrder` 拓扑序 |
| 2 | Scene 级数据 | `TilemapData`（Tilemap.h:20-77）；`Scene::Tilemap/TilemapGen`（Scene.h:121-131）；D3 落位不新增 World 通道 |
| 3 | 地形代数 | `resolveEpoch`：ResolveTilemap 全量 +1（PlayCaches.cpp:335）；落笔事务按 chunk `++resolveEpoch`（TilemapAutotile.cpp:54）；Undo 应用同（TileBrush.cpp:159）——**可作为地形变更签名** |
| 4 | 移动钳制 | MovementSystem 轴分离滑墙（Systems.cpp:775-817，D-②e）——墙边采样越界位移的兜底已在 |
| 5 | 组件登记面 | `ComponentCatalog.cpp` 表尾 id 33；REGISTER_TAG/REGISTER（:458-540）；布局探针 = `ComponentMeta`（ComponentRegistry.h） |
| 6 | 哈希面 | `ComputeStateHash` 按注册 id 序：**每组件名无条件入流** + 池遍历（StateHash.cpp:74-84）→ 新登记组件会改全场景哈希；tilemap 有图才入流（:85-94） |
| 7 | C# 布局护栏 | `LayoutTables.cs` 与登记表 1:1；`tests/script/main.cpp` 断言 `reg.Count()==34` + 逐字段对照 |
| 8 | 并行基建 | `World::Jobs().ParallelFor(n, grain, fn)`（JobSystem.h:65；单线程档就地执行）；AI/Separation 已用 |
| 9 | Editor 预览 | `TickEditor` 也跑全管线（EditorContext.cpp:949）；Edit 场景无 FlowFollower 时系统早退 → overlay 需自建预览场 |
| 10 | overlay 原语 | `PushOverlayLine/Quad`（ViewportRenderer.h:146-149）；SceneView overlay 注入段（ViewportPanels.cpp:402-480）；瓦片工具可见性帧戳（:246-256） |
| 11 | 序列化 | 组件按注册表 name 读写（SceneArchive.cpp:176-210/240-270）；零字段 tag 写 `{}`、读 emplace——NavGoal/NavBlocker 自然入档 |
| 12 | 基准面 | Samples 无头样例（bench-sim 模式）；ci-daily 已有 bench-lights 留档先例（tools/ci-daily.sh:44-55）；09 §2/§6 登记表 |
| 13 | 回归链 | full 31 步（smoke-tile 收批态）；本批无新 smoke 步（overlay 视觉面，机器锚 = 单测 + bench） |

## 2. 文件级分解

| # | 文件 | 动作 | 估行 |
|---|---|---|---|
| T1 ✅ | `docs/Plans/M9/2026-11-09-b5-flowfield.md`（本文件） | 文件级分解 + D-⑤a–h 冻结 + 测试计划 | ~180 |
| T2 ✅ | `Engine/ECS/Tilemap.h` | `NavField` 结构（w/h/walkable 快照/integration u16/dir/epoch/rebuilds/inputSig）+ `TilemapData::nav` 成员（派生，不序列化不入哈希） | ~30 |
| T3 ✅ | `Engine/ECS/NavField.h/.cpp`（新，engine 库） | `GatherNavInputs`（NavGoal/NavBlocker → 格 idx 升序去重）+ `NavSignature`（地形代数+尺寸+格集 FNV）+ `BuildNavField`（多源 4 邻 BFS + 固定邻域序方向）+ `SampleNavField`（双线性；墙格权重排除）+ `NavCellOf` | ~220 |
| T4 ✅ | `Engine/Components/BehaviorComponents.h` + `ComponentCatalog.cpp` | `FlowFollower{float speed=100}` / `NavGoal{}` / `NavBlocker{}`（表尾 id 34–36；tag 走 REGISTER_TAG；新宏置 hashWhenEmpty=false） | ~35 |
| T5 ✅ | `Engine/ECS/ComponentRegistry.h` + `Engine/ECS/StateHash.cpp` | `ComponentMeta.hashWhenEmpty = true` 尾加默认成员；哈希循环空池跳过（仅新组件置 false）——金档零重录 | ~15 |
| T6 ✅ | `Engine/Systems/Systems.h/.cpp` | NavigationSystem 真实现：早退 → 输入收集/签名 → 首建即时/变更摊销（15 tick）→ ParallelFor 采样写 Velocity；重建统计口（次数/max ms） | ~140 |
| T7 ✅ | `Engine/Assets/PlayCaches.cpp` | ResolveTilemap 重解析清 `tm->nav`（旧场不残留；批② 先例） | ~2 |
| T8 ✅ | `Engine/Scripting/dotnet/Lemon.SDK/Interop/{Components.cs,LayoutTables.cs}` | 三组件 C# 镜像（FlowFollower 4B；tag 零成员）+ 布局行表尾追加 + 头注计数 33→36 | ~30 |
| T9 ✅ | `tests/engine/TilemapTests.cpp` + `EcsTests.cpp` + `tests/script/main.cpp` + `TestMain.cpp` | 导航单测族（§4）；注册计数 34→37 ×3 处；checks 绊线上调 | ~320 |
| T10 ✅ | `Samples/bench-td-flow/{main.cpp,CMakeLists.txt}` + `Samples/CMakeLists.txt` | 64×64 带墙场 + 1000 FlowFollower + 周期移目标；NavigationSystem 净时 avg ≤2ms 门禁 + 重建尖峰报数 + `--threads 1` 档 | ~230 |
| T11 ✅ | `Editor/Interaction/TileBrush.h` + `Editor/Panels/TilePalettePanel.cpp/.h` + `ViewportPanels.cpp` + `Strings/{en,zh-CN}/{display,panels}.json` | 流场箭头 overlay：`showFlow` 开关 + 预览场（签名缓存）+ SceneView 箭头绘制（只进 sceneRT）+ i18n | ~110 |
| T12 ✅ | `tools/ci-daily.sh` + `docs/EngineDesign/09-Testing.md` + ADR-021 修订注记 + M9/WIP/AGENTS + DevLog | bench-td-flow 留档 + 09 §2/§6.12 登记 + 门禁落账（2026-11-10 实跑：多线程 nav_avg=0.030ms / 单线程 0.041ms；rebuild_max 0.160/0.142ms） | ~60 |

> 估 ~1.2k 行代码/测试，≤2k 批上限。T2–T7 = 引擎面（可独立构建单测），
> T8–T9 = 护栏/测试，T10 = 判据载体，T11 = 编辑器面。

## 3. 实现级语义定案（ADR 框架内，本文件冻结）

- **D-⑤a NavField 形状**：`TilemapData::nav`（派生缓存，随 Scene）；
  `w/h` = 建场尺寸；`walkable` = 建场时行走性快照（地形+blocker 叠加）——
  采样自洽（场与权重同代），不依赖实时 walkable；`integration` u16（不可达 =
  UINT16_MAX）；`dir` 每格 Vec2（目标格/不可达 = 零向量）；`inputSig` = 输入签名
  （重建比对）；`epoch/rebuilds` = 重建代数/累计次数（测试与 bench 观测）。
  **不序列化、不入 StateHash**（输入 tilemap + 组件已入流；重建确定性由孪生单测钉）。
- **D-⑤b 建场语义**：多源 BFS（4 邻域，源 = 全部 NavGoal 格）。**目标格即使
  solid 也置 0 并作为源**——塔防基地可占不可走格，怪群应涌向基地邻格；被
  NavBlocker 阻挡的目标格不产场（阻挡优先——塔位不是可汇聚目标）；blocked
  （NavBlocker 叠加）格不可扩张。距离 > 65534 饱和为 65534（1024² 蛇形迷宫理论
  上限；TD/ARPG 量级不可达）。方向 = 四邻中 integration 最小者（固定邻域序
  N/E/S/W 平局取先；邻格不要求行走——solid 目标格可被指入，Movement 钳制吸收；
  行走格之间墙格恒不可达 → 天然不指墙）；目标格/不可达 = 零向量。
- **D-⑤c 双线性采样（墙边不穿墙）**：格心坐标 = (i+0.5)·cell；世界点 → 格空间
  连续坐标 fx = x/cell − 0.5。四邻格按权重 (1−tx)(1−ty) 等合成；**权重排除**
  越界格 / 非行走格（建场快照）——被排除格的权重不入分子分母（剩余权重归一）；
  四格全排除 = 零向量（速度清零）。合成向量再 `Normalize × speed`（对角平滑由
  插值涌现）。墙格方向（指向墙内的分量）因此在采样层被结构性剔除；Movement
  滑墙钳制（批②）仍是越界位移的最终兜底。
- **D-⑤d 重建触发与摊销**：输入签名 = FNV64(w, h, resolveEpoch, 目标格集,
  阻挡格集)。首建（nav 空/尺寸不符）= 本 tick 即时；后续签名变化 = 距上次重建
  ≥ **15 tick**（60Hz ≙ 4 次/秒）才重建，否则沿用旧场下帧再试（变更不丢）。
  重建 = 主线程同步（BFS 全程确定性）；采样 = `ParallelFor(n, 128)`（逐实体只写
  自身 Velocity，确定性同批序无关）。目标格集/阻挡格集每 tick 用短 vector 收集
  （目标数 ≪ 格数；排序去重后签名稳定 = 与实体池序无关）。
- **D-⑤e 早退与零重录**：`无 tilemap / 未 resolved / FlowFollower 池空` → 返回，
  零写（既有场景逐位不变）。有 follower 但无 NavGoal → 清场并**零 follower 速度**
  （避免残留漂移）。**新增三组件空池名不入哈希**：ComponentMeta 尾加
  `hashWhenEmpty`（默认 true；导航三组件 false）——否则登记即改全场景哈希流、
  金回放必重录（ADR-021「零重录结构性保证」的机制补全，见 §7 风险①）；组件在场时
  名 + 实体 id 照常入流（在场确定性有哈希贡献）。
- **D-⑤f 三组件**：`FlowFollower{float speed = 100.0f}`（全字段入档/入哈希）；
  `NavGoal{}` / `NavBlocker{}` 零字段 tag（Inspector Add Component 即用；
  NavBlocker 随 prefab 自然入档 = 编辑态预摆塔阻挡不丢；FIELD_RT 纯运行时临时
  阻挡 ⑥ 定案）。NavBlocker 格 = Transform 所在格；与 goa 同格时目标格源语义
  优先（D-⑤b）。
- **D-⑤g bench-td-flow 口径**：程序化 64×64 / cell 32 带墙场（竖墙 + 门洞 +
  柱阵），1000 个 FlowFollower 均布，1 个 NavGoal 每 15 tick 在两格间交替移动
  （强制摊销上限 4 次/秒）。预热 120 帧（建场/哈希稳态）→ 测量 600 帧：
  `Navigation` 系统 avg（采样+转向+摊销重建）**≤2.0ms/帧** = PASS；重建单次
  最大耗时单独报数（≤8ms 观察项，不进均值门禁）。`--threads 1` 与默认多线程
  双档都跑（09 登记 + ci-daily 留档）。退出码 = 门禁裁决。
- **D-⑤h 流场箭头 overlay（批④ 后点亮）**：TilePalette 面板「显示流场」开关
  （`TileBrushState.showFlow`，默认关）。开关开时：场景有可用 nav（Play 态系统
  已建）直接用；否则编辑器按签名缓存**预览场**（`TileBrushState.navPreview`，
  目标/阻挡/地形变更才重建）。SceneView 每格画方向短线 + 箭头（格心 → 格心 +
  dir·0.35·cell），颜色按 integration 由亮到暗；只进 sceneRT（gameRT 零污染）。

## 4. 测试计划（engine-tests 新增族，`RunTilemapTests`）

- **建场几何**：直走廊距离/方向逐格；多源 = 最近目标；不可达 = UINT16_MAX +
  零方向；目标格 = 0/零方向；目标落 solid 格仍为源（邻格指向它）；blocked 格
  不可扩张且改造路；墙边方向不指向非行走邻格（全域遍历断言）。
- **采样**：格心 = 该格方向；四格插值中点 = 两向平均（归一前）；墙格被排除
  （相邻墙的采样不产生墙内分量；构造 X 墙 + 两侧相反场，断言采样向量 x 分量
  不指向墙）；四格全墙 = 零向量；图外 = 零向量。
- **摊销**：周期改目标 → 60 tick 内重建次数 ≤4；无变化 = 0 次重建；首建即时；
  地形 resolveEpoch 变化触发重建。
- **早退/零漂移**：无 tilemap / 无 follower 场景 tick 前后 `ComputeStateHash`
  与 Velocity 逐位不变；NavField 存在与否不入哈希（建场前后同场哈希相等）。
- **孪生世界锁步**：两 World（threads=1 / threads=4）同场景同 seed，各 240 tick
  逐帧 `ComputeStateHash` 全等（重建确定性 + 并行采样确定性）；末态 follower
  位置逐位等。
- **登记/序列化**：三组件 id/尺寸/字段；含 NavGoal/NavBlocker/FlowFollower 的
  场景 Save→Load roundtrip；空池新组件不改变既有场景哈希（§D-⑤e 钉板）。
- **script-tests**：布局表 37 组件逐字段对照（C# 镜像 FlowFollower.speed +
  两 tag）；`reg.Count()==37`。

## 5. 出口判据（机器面，M9.md 批⑤ 行映射）

- [x] bench-td-flow：1000 FlowFollower @64×64，`Navigation` avg ≤2ms（多线程档 +
      单线程档双跑）；重建尖峰单独报数
- [x] 孪生世界锁步单测：threads 1 vs 4 × 240 tick 逐帧哈希全等
- [x] 墙边采样夹具：双线性合成不指穿墙（权重排除墙格）
- [x] 无流场早退零漂移：金回放三档 mismatches=0（零重录；三组件空池不入哈希）
- [x] 摊销 ≤4 次/秒：导航单测重建计数钉板
- [x] 门禁：构建零新增警告 / ctest 4/4 / engine-tests 增量 + 绊线上调 /
      script-tests 增量 / vtable 63 不变 / 回归 full 31/31 / 素材 `--check`

## 6. 不在本批（防蔓延）

A* / FindPath / IsReachable（⑥）；SDK `Lemon.Nav`（⑥）；NavBlocker FIELD_RT
入档口径（⑥）；8 邻域/对角规则/加权地形代价；导航区域手绘笔刷；运行时改图 API；
TD 摆塔状态机与模板（⑦）；流场箭头 smoke 像素断言（overlay 纯视觉面，机制由
采样/建场单测钉住）。

## 7. 已知坑/风险

- ① **新组件登记改全场景哈希**：`ComputeStateHash` 对每个注册组件名无条件入流
  （StateHash.cpp:74-84）——直接加三组件会让 sim/script 金档全部重录，违反
  ADR-021「零重录结构性保证」。机制 = `hashWhenEmpty=false`（仅新组件），
  既有 33 组件默认 true 逐位不变；ADR-021 S3 落修订注记防后人误读。
- ② **早退位置**：必须最先取 `scene.Tilemap()` 判空/判 resolved，再做
  `scene.Pool<FlowFollower>()`（池空即返）——既有场景（金档基准场）每 tick 仅
  两次指针/空判。
- ③ **重建尖峰**：1024² 最大图 BFS 分配 3 个 w×h 缓冲（integration/dir/walkable）
  + 队列 ~4MB 级；TD 64² = 几十 KB。摊销节流保证尖峰 ≤4 次/秒，但单次仍在
  Navigation 系统内（bench 报 max 观察项）。
- ④ **目标格在 solid 上**：若把目标格当不可走处理，怪群会停在邻格外一圈且
  BFS 可能整图不可达（基地是建筑）——D-⑤b 显式让目标格作源（积分 0），邻格
  integration 1；Movement 钳制保证实际不可穿入。
- ⑤ **采样格心偏移**：cell 坐标必须 `x/cell − 0.5`（格心对齐），直接用
  `x/cell` 会让插值半格错位（墙边夹具首跑即可见）。
- ⑥ **采样权重排除后不归一**：排除墙格后必须用剩余权重和归一，否则贴墙时
  速度骤降/方向偏折（不是穿墙而是卡顿）；全排除才归零。
- ⑦ **NavField 与地形走样**：`walkable` 是建场快照；地形变更到下次重建之间
  采样旧场是设计允许的滞后（≤15 tick）。采样不得改读实时 walkable（会与
  integration/dir 不同代，出现指墙向量）。
- ⑧ **孪生测试的线程数**：`WorldDesc.threadCount=4` 在单核 CI 上仍可用（JobSystem
  只是线程数配置）；比较的是哈希流不是耗时。
- ⑨ **bench 目标移动**：每 15 tick 恰好触发一次重建（`>= 15` 阈值）；若改
  16 tick 会落成 3.75 次/秒——D4 口径写 4 次/秒，用 15。
- ⑩ **编辑态预览与 Play 场并存**：overlay 优先用场景 nav（Play/Edit 系统都可能已
  建）；预览缓存键必须含 resolveEpoch + 目标/阻挡格集，否则编辑移动 NavGoal 后
  箭头不刷新。
- ⑪ **C# 布局行表尾追加**：`LayoutTables` 顺序 = C++ 登记序；三行必须追加在
  BlobShadow2D 之后（id 34/35/36），中插即错位报错（护栏会抓，但先按序写）。
- ⑫ **回归期严禁并行 bench/金回放**（自造 GPU 争用，M8.5 批⑭ 教训）。
- ⑬ 工作树既有未提交件（bench 重锚四文件 + demo/svr-test anim 夹具 +
  `.workbuddy-ai/`）：本批不动，提交期分面。

## 8. T12 门禁实测（2026-11-10）

- **构建**：全目标零错误零新增警告（仅既有 ld duplicate libraries 提示）。
- **ctest**：4/4（engine-tests / imgui-isolation / script-tests / pkg-pe-selftest）。
- **engine-tests**：**35,842**（+56：流场 BFS 几何/多源/solid 目标/阻挡改道/双线性
  墙排除/摊销恰 4 次/早退零漂移/场不入哈希/孪生 threads 1 vs 4 锁步/组件登记与
  空池哈希闸/存档 roundtrip；绊线 35,750→**35,800**）。
- **script-tests**：**2,085**（+16：布局表 37 组件逐字段对照，含 FlowFollower.speed
  + 两 tag；vtable **63** 不变）。
- **回归 full**：**PASS=31 FAIL=0**（smoke-tile 等全绿；bench-survivor **83** ≥ 65）。
- **金回放三档**：sim-st `mismatches=0` / sim-mt `mismatches=0` / script
  `mismatches=0`（**零重录**——`hashWhenEmpty` 闸生效的机器实证）。
- **bench-td-flow**（`--frames 600`，预热 120）：
  - 多线程：`nav_avg=0.030ms` / nav_max 0.189 / rebuilds=41 / rebuild_max 0.160ms；
  - 单线程：`nav_avg=0.041ms` / nav_max 0.173 / rebuilds=41 / rebuild_max 0.142ms；
  - 门禁 ≤2.0ms 双档 PASS（余量 ~50×）；重建峰值远低于 8ms 观察线。
- **流场箭头 overlay**：TilePalette 开关 + 系统场/预览场双源 + 抽稀绘制（只进
  sceneRT）；回归 smoke-tile 未回归（overlay 默认关，视觉面人工可验）。

## 9. 2026-11-10 review 修订注记（T2/T3 口径更新）

- T2/T3 的 `integration u16 / 65534 饱和 / UINT16_MAX 不可达` **已改判**：积分场改
  `u32`、不可达 `UINT32_MAX`、无饱和。原因 = 饱和区 `dir` 全零（远处单位停住），
  上文 §3/§7 记为「方向可能非最优」属低估；`kTilemapMaxDim=1024²` 允许大图、
  ARPG 会踩。夹具 = `TestNavFieldLongPathNoSaturation`（600×256 蛇形迷宫，≈76672）。
- T3 `NavSignature` / `BuildNavField` 增加输入自归一化：§3 所述「升序去重」不再是
  调用方契约，公开 API 直接接乱序/重复输入亦正确；正常路径零分配、金回放 mix
  序列逐位不变。夹具 = `TestNavFieldUnorderedInputs` + 恒真断言订正。
- 上文 T 表保留原始批内记录不改；落地见 [review DevLog](../../DevLog/2026-11-10-m9-b5-review-fixes.md)。

