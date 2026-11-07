# M9 开工 —— Tilemap + TD 模板规划设计落账（批⓪ 文档面）

- 日期：2026-11-07（用户开工令："开 M9 Tilemap + TD 模板（预估 5–7 周）：Tilemap/自动瓦片/FlowField/A*/摆塔状态机 + tower-defense 模板 + 图鉴。出口判据 = TD 模板 10 波通关、千怪走流场 CPU ≤2ms。先出规划设计文档"）
- 结论先行：**批⓪ 纯文档批完成**——[M9.md](../Plans/M9/M9.md) 枢纽页（现状盘点 12 条 + 批次 ⓪–⑨ + 判据映射 + 架构债对表）+ [批⓪ 设计定形](../Plans/M9/2026-11-07-b0-design-and-kickoff.md)（数据形状提案 + D1–D10 决策点 + 测试计划 + 风险）。**D1–D10 待用户追认**，追认后 ADR-021 落账 + 02/03/05/06 修订注记，批① 开工。零代码改动。
- 08 登记：§0 M9 行挂开工状态 + §2 M9 段开工注记。

## 1. 现状盘点要点（代码核实）

| 事实 | 证据 | 含义 |
|---|---|---|
| NavigationSystem = M2 占位 | `Engine/Systems/Systems.cpp:701` | ⑤ 填真实现；无流场早退 = 零重录结构性保证 |
| 渲染路径 B（顶点展开）未实现 | `Engine/Renderer/RHI.h:5` 注 | D1 改判：tilemap 走路径 A chunk 烘焙精灵实例（02 §3.3 修订） |
| tilemap/RLE 段预留未实现 | `Engine/Serialization/SceneArchive.h:3` | ① 增量键落地（schemaVersion 维持 2） |
| World 通道聚合 hub（#L39：按值持 8+ 非 ECS 通道） | `Engine/ECS/World.h` | 触发线 = 新增第 9 通道 → D3 Scene 级落位避开 |
| 编辑器无笔刷/模式栈 | `Editor/Interaction/` 仅 ViewportRenderer | ④ 是最大工期风险；最小笔刷态 + 可后移出关键链 |
| 消费面全齐 | WaveDirector/ADR-020 塔作者路径/RmlUi+UIDocument/Meta col.* 键 | TD 模板与图鉴纯消费，零新基建类别 |

## 2. 十决策点（提案，待追认）

D1 渲染路径 A chunk 烘焙（省顶点管线）/ D2 4 邻域 BFS + 双线性采样 / D3 Scene 级 TilemapData（避 #L39）/ D4 千怪 2ms = bench-td-flow 采样+转向+摊销重建口径 / D5 单层 + 碰撞派生（多层裁剪）/ D6 笔刷五件（椭圆裁剪）/ D7 刷怪工厂不改（TD 怪纯 C++ 组件、塔走 Instantiate.Prefab）/ D8 波次消费 WaveDirector 组件（ADR-012 D2 既定）/ D9 M8/M8.5 走查窗口与 M9 并行（开工令隐含，WIP 原"P0 全过才轮 M9"口径改判）/ D10 素材 CC0 优先 + 程序化 47 变体兜底。

## 3. 批次与判据映射

⓪ 设计 → ① 数据面（RLE/.tileset/StateHash 空态零字节）→ ② chunk 渲染+碰撞钳制 → ③ 自动瓦片 47 变体 → ④ TilePalette → ⑤ FlowField（bench-td-flow ≤2ms）→ ⑥ A*+动态阻挡 → ⑦ TD 模板（smoke-td 10 波通关）→ ⑧ UI+图鉴（500 条 ≤3ms + arena <64KiB）→ ⑨ 收口。估 16–24 工作日（+走查支持期缓冲），立项 5–7 周口径内；③④ 不在模板关键链（紧排期可后移）。vtable 预计 60→~70（ADR-018 线 72 余量收窄，接口面从紧）。

## 4. 待用户

- **D1–D10 追认**（批① 开工前置；可整批追认或逐条改判）。
- M8 动画系列 + M8.5 作者路径真人走查窗口维持不设期（D9 并行口径；窗口先到则代码批让路，M8.5 批① 同款排序）。
- bench-survivor 门禁重锚（76.5）仍正交待拍（WIP 既有项，与本段无关）。