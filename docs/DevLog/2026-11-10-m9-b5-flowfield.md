# M9 批⑤ FlowField —— 4 邻域积分场 + 双线性采样 + 摊销重建 + bench-td-flow

- 日期：2026-11-10（机器面收批；工作跨 2026-11-09 夜）
- 批文件：[2026-11-09-b5-flowfield.md](../Plans/M9/2026-11-09-b5-flowfield.md)
- 设计权威：[ADR-021 D2/D3/D4/S3](../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md)；[03 §7/§14](../EngineDesign/03-ECS-Runtime.md)；[M9.md 批⑤](../Plans/M9/M9.md)
- 上游：批② walkable 派生 + Movement 滑墙钳制 / 批③ 落笔事务 bump `resolveEpoch` / 批④ tilemap 编辑器

## 1. 做了什么

1. **NavField 派生缓存**（`Engine/ECS/Tilemap.h`）：挂 `TilemapData::nav`（Scene 级，
   随换场清）——`walkable` 建场快照 + `integration` u16 + 每格 `dir` + `inputSig`
   + `epoch/rebuilds` + 重建耗时。**不序列化、不入 StateHash**（输入 tilemap +
   NavGoal/NavBlocker 已入流；重建确定性由孪生单测钉住）。
2. **建场/采样纯逻辑**（`Engine/ECS/NavField.h/.cpp`，新）：
   - `GatherNavInputs`：NavGoal/NavBlocker + Transform → 格 idx（升序去重，签名与
     实体池序无关）；`NavSignature` = FNV64(w,h,resolveEpoch,格集)；
   - `BuildNavField`：多源 4 邻 BFS（65534 饱和 / UINT16_MAX 不可达）；方向 =
     四邻最小积分（固定 N/E/S/W 平局序）；solid 目标格作源、被 NavBlocker 阻挡的
     目标格不产场；blocked 格不可扩张；
   - `SampleNavField`：格心对齐双线性；越界/**非行走格权重排除**（D-⑤c 墙边不
     指穿墙；剩余权重归一；四格全排除 = 零向量）。
3. **三组件**（id 34–36；`BehaviorComponents.h` + `ComponentCatalog.cpp`）：
   `FlowFollower{float speed=100}` / `NavGoal{}` / `NavBlocker{}`（tag 零字段，
   Inspector Add Component / 序列化 / 哈希零编辑器代码）；C# 镜像 + LayoutTables
   行表尾追加（37 组件）；i18n 中英双语。
4. **NavigationSystem 真实现**（#5 槽，`Systems.cpp`）：早退序 = 空图 → 未解析 →
   FlowFollower 池空（金档基准场两次判空）；输入签名变化 → 首建即时、后续
   ≥15 tick（≙ ≤4 次/秒）摊销重建；`ParallelFor(n,128)` 双线性采样 × speed 写
   Velocity；无目标 = 清场 + 归零速度。
5. **哈希零重录闸**（`ComponentRegistry.h` / `StateHash.cpp`）：`ComponentMeta.hashWhenEmpty`
   尾加默认 true；导航三组件置 false——**空池名不入哈希流**（既有 33 组件逐位
   不变），在场时名 + 实体 id 照常入流。ADR-021 S3 落修订注记。
6. **bench-td-flow**（`Samples/bench-td-flow/`，新）：64×64 带墙场 + 1000
   FlowFollower + NavGoal 每 15 tick 交替移动；预热 120 帧 + 测量 600 帧；
   `Navigation` 净时 avg ≤2ms 门禁 + 重建峰值观察项；单/多线程双档；ci-daily
   留档 + 09 §2/§6.12 登记。
7. **流场箭头 overlay**（批④ 挂起项点亮）：TilePalette「显示流场箭头」开关；
   系统场可用直接用，编辑态无 FlowFollower 时按签名缓存预览场（NavGoal/阻挡/
   地形变更才重建）；SceneView 格心短线 + 箭头（积分距离分级色；>16k 格抽稀）；
   只进 sceneRT。

## 2. 冻结语义（批文件 D-⑤a–h）

- 4 邻 BFS 多源；方向固定 N/E/S/W 平局序；不可达/目标格零向量；距离饱和 65534。
- 目标格即使 solid 也作源（基地可占不可走）；NavBlocker 阻挡优先（阻挡目标不产场）。
- 采样墙格权重排除（不指穿墙）；剩余权重归一；四格全排除 = 零速度。
- 重建触发 = 目标/阻挡格集或 `resolveEpoch` 变化；首建即时，其后 ≤4 次/秒。
- 早退 = 空图/未解析/无 follower；无目标 = 清场 + 归零（不残留漂移）。
- NavField 不入档不入哈希；新增组件空池名不入哈希（金档零重录机制）。

## 3. 测试与门禁（2026-11-10 实测）

- **BFS/几何**：走廊距离/门洞/孤立口袋不可达；多源最近；solid 目标邻格指向；
  阻挡改道 + 平局 N 先；签名稳定/随输入变化。
- **采样**：格心 = 格方向；同向边界混合；**墙格权重排除**（手工场墙格带陈旧
  反向 dir，边界 50/50 采样仍只取可走侧——删 walkable 判即红）；四格全墙/图外
  = 零。
- **系统**：60 tick 周期移目标恰 4 次重建（1/16/31/46）；静止零重建；地形代数
  bump 触发；follower Velocity 非零（采样 → Movement 真移动）。
- **早退/哈希**：无 tilemap（有 follower/goal）10 tick 哈希逐位不变；有图无
  follower 不建场零漂移；场建前/后同场哈希相等；空池 tag 增删哈希精确还原。
- **孪生世界**：threads 1 vs 4 × 240 tick 逐帧 `ComputeStateHash` 全等（重建 +
  并行采样确定性）。
- **组件/存档**：id/尺寸/字段；FlowFollower+NavGoal+NavBlocker Save→Load roundtrip。
- **门禁**：构建零新增警告 / ctest **4/4** / engine-tests **35,842**（+56，绊线
  **35,800**）/ script-tests **2,085**（布局 37 组件）/ vtable **63** / 回归 full
  **31/31**（bench-survivor 83 ≥ 65）/ **金回放三档 mismatches=0（零重录）** /
  bench-td-flow：多线程 `nav_avg=0.030ms`（rebuilds=41 / rebuild_max 0.160ms）、
  单线程 `nav_avg=0.041ms`（rebuild_max 0.142ms）——判据 ≤2ms 双档 PASS，重建峰值
  远低于 8ms 观察线。

## 4. 决策与偏离

- **`hashWhenEmpty` 机制补全**（本批唯一设计增量）：ADR-021 S3 冻结了「注册表尾
  加三组件」，但 `ComputeStateHash` 对每个注册组件名无条件入流——直接登记会让
  全部场景哈希漂移、三金档必重录，与 ADR「零重录结构性保证」冲突。改为
  ComponentMeta 尾加开关（默认 true 保既有逐位），导航三组件 false；在场贡献
  不变。金回放三档实跑 mismatches=0 为机器实证；ADR-021 落修订注记。
- **目标格 solid 语义**：基地/建筑常占不可走格；目标格置 0 并扩张（邻格 dist 1），
  否则怪群会停在外圈且基地不可走时整图可能无场。Movement 滑墙钳制吸收指入位移。
- **NavBlocker 阻挡目标 = 不产场**（而非"置 0 不扩张"）：阻挡优先语义更直观，
  塔位不应吸引怪群；批⑥ FIELD_RT 定案时再复核。
- **采样快照自洽**：NavField 存建场 walkable 快照而非读实时网格——地形变更到
  下次重建之间允许滞后（≤15 tick），但采样不会出现「新网格 + 旧方向」代差指墙。
- **overlay 预览场**：编辑态 NavigationSystem 因无 follower 早退，作者摆 NavGoal
  时看不到箭头 → 编辑器自建签名缓存预览场；Play/有 follower 时优先系统场。
- **bench 目标周期 15 tick**：恰对齐摊销窗（`>= 15`），每次移动触发重建 =
  4 次/秒上限压测；16 tick 会落成 3.75 次/秒。

## 5. 已知边界/后续

- 1024² 最大图整场重建 = 3 个 w×h 缓冲 + 队列（4MB 级）；摊销节流 ≤4 次/秒，
  单次尖峰进 bench 的 `rebuild_max` 观察项（TD 64² 实测 0.16ms）。
- ~~距离 u16 饱和 65534：>65k 格路径的蛇形迷宫方向可能非最优（M9 图量级不可达）。~~ **2026-11-10 review 已修并升级定级**：原饱和区四邻积分相同 → `dir` 全零 = 远处单位**完全不动**（非「非最优」），且 `kTilemapMaxDim=1024²` 允许、ARPG 是目标品类。积分场改 u32 无饱和，600×256 蛇形迷宫（路径 ≈76672）夹具钉板，见 [review DevLog](./2026-11-10-m9-b5-review-fixes.md)。
- NavBlocker 随 prefab 入档 = 自然组件；纯运行时临时阻挡（FIELD_RT）与
  FindPath/IsReachable 预算队列 = 批⑥ 既定输入。
- 流场箭头 overlay 为视觉面，无 smoke 像素断言（机制由建场/采样单测钉住）；
  真人观感随 M9 收口走查项。
- 批⑥ 开工第一动作：A* + 动态阻挡（FindPath 三态 / IsReachable 独立 BFS +
  假设阻挡 / SDK Lemon.Nav 尾加槽，vtable 63 → ~70 余量收窄，接口从紧）。
  **（2026-11-10 review 后改判：批⑥ 收缩、批⑦ 提前——见 §7。）**

## 6. 门禁实证落盘（2026-11-10 补记）

- `tools/ci-daily.sh` 全量跑（工作树 = 批⑤ 未提交态，报告 HEAD 记批④
  `795e03e`）：`build/ci-reports/2026-11-10-m9-b5-baseline.log`（review 轮归档改名）。
  增量构建 OK / ctest **4/4** /
  回归 full **PASS=30 FAIL=1** / bench-survivor **85** ≥ 65 / bench-lights 193 /
  bench-td-flow **0.030ms**（多线程）· **0.040ms**（单线程）/
  **金回放三档 mismatches=0**（sim-st / sim-mt / script）。
- 唯一红 = `anim-chain smoke` 注入抖动族（`retry_step` 两跑皆红）。隔离三连
  `rc=0` 全绿：`build/ci-reports/2026-11-10-m9-b5-baseline-anim-isolate.log` → 按 09 §9 归因
  环境抖动，31 步口径判全绿（与 §3「31/31」一致）。此前该数字只有文字记录、
  无落盘日志可复核，本节补齐实证链。
- 复核复跑（review 轮）：ctest 4/4 / engine-tests **35,842** / bench-td-flow
  0.031ms（多）· 0.041ms（单），rebuilds=41、rebuild_max≈0.14ms。

## 7. 2026-11-10 review 后重排（用户「按建议执行」）

- 批⑤ 分面提交；review 中危三项（旧瓦残留 / u16 饱和 / 签名有序依赖）另起
  修复批，见 [review 修复 DevLog](./2026-11-10-m9-b5-review-fixes.md)。
- **批⑥ 收缩**：A* / FindPath / `Lemon.Nav` 无 TD 模板消费者（怪全走流场），
  且会把 vtable 63→~70 逼近 ADR-018 拆表线 72 → 后置为「按需」；防封路改由
  生成器固定建造台 + 预铺开放通道保证（批⑦ 无 `Lemon.Nav` 亦可闭环）。
- **关键链改判**：⓪→①→②→⑤→**⑦**→⑧→⑨，③④ 已提前完成、⑥ 退出关键链；
  目的 = 先交付「TD 10 波通关」可玩模板，再补导航查询面。
