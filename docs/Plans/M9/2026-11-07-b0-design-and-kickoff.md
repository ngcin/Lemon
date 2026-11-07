# 批⓪ —— M9 设计定形与开工盘点（Tilemap + TD 模板 + 图鉴）

Status: done（2026-11-07 文档面；**D1–D10 用户 2026-11-08 整批追认——[ADR-021](../../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md) 落账 + 设计分册修订注记生效；批① 待开工令**）

> **修订块**
> - **r2（2026-11-08 追认）**：用户整批追认 D1–D10 → [ADR-021](../../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md) 落账（含批⑥ 既定输入后果条）+ 02/03/05/06 修订注记 + AGENTS .tileset 命名登记；§9 收尾动作 1/2/4 勾销，余 = 批① 建文件（待开工令）。决策口径零变更；[追认 DevLog](../../DevLog/2026-11-08-m9-ratify-adr021.md)。
> - **r1（2026-11-07 评审轮）**：外部评审（[快照](../../Reports/2026-11-07-m9-b0-plan-review.md)，事实核验 12 条全过）P2×3 + P3×4 **全采纳**，主 agent 复审另补三处加固：① 批② 判据依赖倒置在**基线顺序下同样成立**（② 本就先于 ④，非仅后移情景）→ 改夹具口径；② 防封路查询是**假设阻挡**语义（候选格尚未落塔）→ IsReachable 带假设阻挡参；③ NavBlocker 入档口径修正 = 随塔 prefab 自然入档优先（FIELD_RT 仅纯运行时临时阻挡）。另发现 05 内部笔刷清单不一致（§2 面板表五件 vs §7 六件），修订注记两处对齐。落账 = §2.3/§2.6/§5/§6/§9 就地修订（原文不另存，修订以本块为准）+ [M9.md](./M9.md) 同步 + 08 §0 行补齐 47 变体判据 + AGENTS.md script-tests 基线行 2,049→2,063。**D1–D10 决策本身零变更，仍待追认。**
> - r0（2026-11-07）：初版落账。

> 主题：M9 开工前的设计定形批（M8 批⓪ / M8.5 批⓪ 同款纯文档批）。产出 = 现状盘点 + 数据形状/接口面提案 + 十决策点 + 批次判据细化 + 测试计划。零代码改动。
> 输入：用户开工令 2026-11-07（"开 M9 Tilemap + TD 模板（预估 5–7 周）……出口判据 = TD 模板 10 波通关、千怪走流场 CPU ≤2ms。先出规划设计文档"）。
> 枢纽页：[M9.md](./M9.md)；出口判据权威 = [08 §0 M9 行](../../EngineDesign/08-Development-Roadmap.md)（含"自动瓦片 47 变体正确"与"图鉴 500 条 ADR-008 预算内"两条随迁/细化判据）。

## 1. 现状盘点（代码核实，证据见 M9.md §1）

- **导航零实现**：`NavigationSystem` = M2 占位（`Engine/Systems/Systems.cpp:701`，管线 #5 槽已在）；FlowField/A* 全库无代码。
- **渲染只有路径 A**：路径 B（顶点展开）未实现（`Engine/Renderer/RHI.h:5` 注"路径 B 进 M6 时再扩"）——02 §3.3 "地形走路径 B chunk 烘焙"是未落地设计，本批 D1 改判。
- **tilemap 段预留**：`SceneArchive.h:3` "viewport/tilemap/RLE 段 M6 扩展"未实现；06 §3 已有 `"tilemap":{terrain,collision}` RLE 形状草案。
- **地形钳制零实现**：`SpatialHash.h:6` 静态层接口预留；03 §6 `ResolveMove` 未落地。
- **World 通道聚合 hub**（#L39 登记口径 = 按值持 8+ 非 ECS 通道：RtUi/Cards/Clips/Controllers/Fx/Saves/Tables/Tweens/Audio 族）——触发线 = 新增第 9 通道，本段数据落位必须避开（D3）。
- **编辑器无笔刷/模式栈**（05 §3 三件套尚在设计面）；TilePalette 在 M4 面板冻结名单内（解冻先例 = AnimationEditor，M6a 批②）。
- **消费面全齐**：WaveDirector 16 波组件（ADR-012 D2 波次留组件）/ 塔作者路径 prefab+脚本字段（ADR-020，[demo/td-author-path](../../../demo/td-author-path/README.md) 已进回归链）/ RmlUi+UIDocument+theme token/dp（M6b ③a–③d-2）/ `Save.Chan.Meta` 收集键约定 `col.<id>.state/count`（06 §10）/ `UI.SetItems`（图鉴机制）。
- **基线**：回归 full 29 步 / 单测 35,364（绊线 35,000）/ script-tests 2,063 / vtable 60 / 组件 id 至 33 / 系统 21 / 金回放三档（m8b5 sim 双档 + m8b1 script）。
- **素材缺口**：yami-dungeon 无 tileset；06 §7 "地面 2 风格 + 自动瓦片全套变体"未入库（D10）。

## 2. 数据形状提案（追认后冻结；变更走修订注记）

### 2.1 `.tileset` 资产（新类型，06 §2.2 tileset 行落地）

```json
{ "schemaVersion": 1, "name": "ground", "cell": [32, 32],
  "tiles": [ { "sprite": "<16位hex guid>", "solid": false, "group": 0 } ],
  "autotile": { "group": 1, "maskToTile": [ /* 256 项：8位掩码 → tiles 下标 */ ] } }
```

- `tiles[]` 下标 = 场景 RLE 存的瓦片号；`sprite` = 精灵 GUID（06 §2.1 真源口径，装载期解析 spriteId）；`solid` = 碰撞标志（**碰撞层 = 派生，不另存网格**，D5 单层裁剪）。
- `group`：0 = 不参与自动瓦片；同组邻居 = 连通。`autotile.maskToTile` = 256 项查表（8 位邻居掩码 → 47 变体之一；表外置数据 = 05 §11 "坐标表外置"口径，Editor-RPG2D Group+friends 数据结构参照）。
- 扩展名 `.tileset`；`AssetType` 尾加 `Tileset`（字符串名序列化口径核对 = ADR-012 后果条先例）；TypeOf 识别 + AssetBrowser 双击打开 TilePalette（05 §5 双击通道先例）。
- 导入校验：tiles 数 ≤4096 / sprite guid 悬空红字 / maskToTile 长度恰 256 且值域合法（坏档拒载不炸）。

### 2.2 场景 tilemap 段（增量键，schemaVersion 维持 2）

```json
"tilemap": { "w": 40, "h": 24, "cell": 32, "tileset": "<guid hex>",
             "tiles": "<RLE 字符串>" }
```

- 无键 = 无 tilemap（旧档零漂移，M8.5 `scripts[].fields` 同款增量先例）；06 §3 草案的 `collision` 键不落地（碰撞派生自 tileset.solid，D5）。
- **RLE codec**：引擎 C++ 单源（编辑器/运行时/测试三处共用，06 §3 纪律）；文本形态 `次数x值;次数x值;…`（十进制、可 diff；单例省 `1x`）；解码校验展开长度 == w×h、值域 < tiles 数，越界拒载红字。形状细节批① 冻结 + 黄金向量单测。
- StateHash：**有 tilemap 才入哈希流**（空态零字节 ⇒ 三金档逐位不变，零重录结构性保证）；入哈希面 = w/h/cell/tileset guid/tiles 展开序。导航场为派生缓存不入哈希（输入 = tilemap + NavGoal/NavBlocker 组件已入哈希，重建确定性由孪生单测钉住）。

### 2.3 运行时结构（Scene 级，D3）

```cpp
struct TilemapData {           // Scene 持有（随换场清；非 World 通道，#L39 不触发）
    uint32_t w, h, cell;
    uint64_t tilesetGuid;      // 装载期解析 → spriteId/solid/group 表快照
    std::vector<uint32_t> tiles;
    std::vector<uint8_t> walkable;   // 派生：!solid（编辑/装载期重算）
    // 渲染 chunk 缓存（16×16 tile/chunk，脏标记）+ NavField 派生缓存住此
};
struct NavField {              // 流场（派生，不序列化）
    std::vector<uint16_t> integration;  // BFS 距离，不可达 = UINT16_MAX
    std::vector<Vec2> dir;              // 每格方向（指向最小积分邻居）
    uint64_t epoch;                     // 重建代数（摊销/脏判定）
};
```

- 新组件三件（组件注册表尾加，id 34–36，Inspector/序列化零编辑器代码）：
  - `FlowFollower { float speed; }` —— 走流场（NavigationSystem 消费）；
  - `NavGoal {}` —— 标记 + Transform = 流场目标（多目标 = 多源 BFS）；
  - `NavBlocker {}` —— 标记 + Transform = 运行时动态阻挡格（塔占位）。**入档口径（r1 评审轮修正）**：随塔 prefab 携带 = 普通注册组件自然入档（编辑态预摆塔装载后阻挡不丢）；FIELD_RT（入哈希不入档）仅适用于纯运行时临时阻挡，批⑥ 定案。
- `NavigationSystem`（#5 占位填真）：无 NavField/无 FlowFollower = 早退（既有场景逐位不变）；有则采样写 Velocity。A* 查询预算 32/帧、超出入队下帧（03 §7 口径）。

### 2.4 渲染（D1：路径 A chunk 烘焙）

- 16×16 tile/chunk → 烘焙为精灵实例段（每 tile 一 quad，走现有实例化合批管线）；**脏 chunk 才重建**（编辑落笔/装载），重建上传 ≤4 chunk/帧防尖峰（02 §5 口径平移）。
- 排序：地形 chunk 走专属 sortingLayer + orderTier 垫底（M8 批⑤ orderTier 先例 = 跨纹理页负序背景整批垫底）；批② 实测钉板。
- 编辑器 SceneView 与运行时**同一提取路径**（05 §7 "编辑器不另做预览路径"纪律）。
- 规模论证：TD 地图 40×24 ≈ 960 quads ≪ bench-mow 10 万实例基线——路径 B 的带宽收益在 2D 模板规模不成立，省一套顶点管线基建；触发再评估（M9.md §5 债表）。

### 2.5 自动瓦片（47 变体）

- 8 位邻居掩码（N/NE/E/SE/S/SW/W/NW，同 group = 1）→ `maskToTile[256]` 查表；标准 47 变体 = 256 掩码的等价类压缩（表数据外置，生成规则单测钉板）。
- 落笔重算 = 笔画格 + 8 邻（3×3 区域）；矩形/洪水工具同协议（dirty-rect，duality MIT 思想）。
- 测试夹具 = 程序化 47 变体表（hermetic，不依赖外部素材）；全 256 掩码映射 + 边界/角落/孤岛/单格夹具单测。

### 2.6 SDK 面（vtable 尾加 ~10 槽，60→~70；ADR-018 线 72 余量收窄，接口从紧）

- `Lemon.Tilemap`：`Width/Height/CellSize`、`GetTile(x,y)`、`IsWalkable(x,y)`、`WorldToCell/CellToWorld`（查询合并批量口，防槽位膨胀）。
- `Lemon.Nav`：`SampleFlow(worldPos) → Vec2`、`FindPath(from,to)`（A*；**三态返回 = 成功/不可达/待算**——空数组不区分"超预算下帧重试"与"真不可达"，r1 评审轮定案；具体返回形状批⑥ 冻结）、`IsReachable(from,to[,假设阻挡格])`（**独立单源 BFS 染色，O(w×h)，不吃 A* 32/帧预算队列**——摆塔验证是用户动作频率，同步必答；**假设阻挡参** = 候选格尚未落塔时的封路预检，r1 复审加固）、`SetDirty()`（运行时阻挡变更通知）。
- 编辑面写笔刷不经 SDK（编辑器 C++ 直写 + Undo）；运行时改图（如有）归后续触发登记，M9 不做。

## 3. 接口面与消费链

```
.tileset 资产 ──导入──▶ AssetDatabase（AssetType::Tileset）
.scene tilemap 段 ──装载──▶ Scene.TilemapData（walkable 派生 + chunk 烘焙 + StateHash 面）
NavGoal/NavBlocker + TilemapData ──重建──▶ NavField（摊销 ≤4 次/秒，03 §7）
FlowFollower ──NavigationSystem #5──▶ Velocity ──Movement #7──▶ Transform（地形钳制）
模板 C#：摆塔状态机（Nav.IsReachable 防封路 + Instantiate.Prefab 带脚本字段）
        波次 = WaveDirector 组件（ADR-012 D2）  经济/胜负 = GameFlow 事件订阅
        图鉴 = UI.SetItems + Save.Chan.Meta col.* 键（M6b ③e 随迁）
```

- **摆塔状态机住模板 C# 层**（05 §3.4 骨架：Idle → HoverPreview(幽灵+合法性着色) → Confirm/Cancel）：合法性 = walkable + 无占位 + 不封路（IsReachable）+ 金币足；预览与放置共用同一规则函数。引擎只暴露查询原语，不进玩法状态机——与 td-author-path "脚本配表、引擎执行" 口径一致。
- **TD 怪不带脚本**：FlowFollower/Health/Mover 纯 C++ 组件，Death 事件 → C# 经济/收集订阅——避开"刷怪工厂出生不解析脚本"敞口（D7 维持 M8.5 批⑥ 拍板）。
- **TD 塔运行时摆放** = `Instantiate.Prefab(AssetRef)`（解析 scripts[]，M8.5 已验证通道）+ NavBlocker 占位 + NavField 重建。

## 4. 决策点 D1–D10（2026-11-08 用户整批追认，[ADR-021](../../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md) 落账）

| # | 决策 | 提案（推荐） | 理由/备选 |
|---|---|---|---|
| D1 | Tilemap 渲染路径 | **路径 A chunk 烘焙精灵实例**（02 §3.3 路径 B 条款修订） | 模板规模 ~1k quads ≪ 10 万基线；省顶点管线基建；编辑器/运行时同路径。备选 = 路径 B 顶点展开（带宽优但基建成本高，触发再评估） |
| D2 | 流场邻域 | **4 邻域 BFS 积分场 + 双线性采样平滑** | 确定性简单 O(w×h)；对角移动由采样平滑涌现。备选 = 8 邻域（对角穿角问题需额外规则，成本不抵收益） |
| D3 | 数据落位 | **Scene 级 TilemapData + NavField 派生缓存**；不新增 World 通道 | #L39 第 9 通道触发线避开；随换场清天然正确；StateHash 空态零字节保零重录 |
| D4 | 千怪 2ms 口径 | **bench-td-flow：1000 FlowFollower @ 64×64 场，NavigationSystem 净时（采样+转向）+ 摊销重建 ≤2ms/帧**（周期移目标触发重建；多线程/单线程双档，09 登记） | 对齐 03 §14 "AI/Behavior+流场采样 1.5ms" 预算族；重建尖峰单独报数（摊销进均值，尖峰 ≤8ms 观察项） |
| D5 | tilemap 层数 | **单层 terrain + 碰撞派生自 tileset.solid**；多层/逐格碰撞覆写裁剪 | TD/ARPG 走位单层够用；06 §3 collision 独立层草案不落地（形状简化，后续触发再扩） |
| D6 | 笔刷工具集 | **笔刷/矩形/洪水/取色/擦除五件**；椭圆裁剪（05 §7 清单收窄） | 五件覆盖 TD 地图作者路径；椭圆使用率低，砍单序先砍 |
| D7 | 刷怪工厂出生带脚本 | **不改**（M8.5 批⑥ 拍板维持）——TD 怪纯 C++ 组件、塔走 Instantiate.Prefab | M9 无规模化"出生带脚本"需求触发；候选登记保留 |
| D8 | TD 波次消费 | **WaveDirector 组件**（ADR-012 D2 既定：波次留组件；配置表 ADR 产出只消费） | 零新编辑面；Inspector DrawArraySeg 已可编辑；表驱动波次 = 用户项目自选（svr-test 先例） |
| D9 | M8/M8.5 走查窗口 | **与 M9 并行不阻塞**（开工令隐含；WIP 原"P0 全过才轮 M9"口径改判） | 纯文档批⓪ 先行零交叠；代码批① 开工前若走查窗口先到则先收走查（M8.5 批① 同款排序） |
| D10 | tileset 素材 | **CC0 素材入库优先，程序化 47 变体兜底**（测试夹具必须程序化 hermetic） | yami-dungeon 无 tileset；06 §7 清单缺口；素材随③/⑦ 批入库登记 THIRD_PARTY |

## 5. 批次判据细化（文件级分解开批时落各批文件）

| 批 | 主题 | 出口判据（机器面） |
|---|---|---|
| ① | 数据面 | RLE 往返不动点 + 黄金向量 + 坏数据拒载；tilemap 段 roundtrip；**无 tilemap 旧档/金回放三档零重录实证**；.tileset 解析校验单测；StateHash 空态零字节钉板 |
| ② | 渲染+碰撞 | **夹具 .scene（含 tilemap 段）编辑器装载截图 vs Play 截图同画面**（同一提取路径的机器证明不依赖笔刷 UI——交互摆图在 ④，r1 评审轮改口径）；脏 chunk ≤4/帧重建；walkable 派生 + Movement 钳制滑墙单测；bench-mow/survivor 门禁不降 |
| ③ | 自动瓦片 | **全 256 掩码 → 47 变体映射钉板** + 边界/角落/孤岛夹具；落笔 3×3 重算正确；素材入库（D10） |
| ④ | TilePalette | 面板解冻 + 五件工具（D6）+ 碰撞标志编辑 + Undo 笔画合并；smoke-tile 进回归链（画→存→重开逐位一致）；流场箭头 overlay（⑤ 后点亮） |
| ⑤ | FlowField | **bench-td-flow 千怪 ≤2ms（D4 口径，双线程档）**；孪生世界锁步单测（重建确定性）；**墙边采样夹具**（双线性合成不得指穿墙——权重排除墙格或 ② 钳制兜底，机制批⑤ 定，r1 评审轮 D2 附议）；无流场早退 = 金回放零重录；摊销 ≤4 次/秒 |
| ⑥ | A*+阻挡 | 最短路正确性（含不可达/预算溢出排队）；**FindPath 三态契约（成功/不可达/待算）钉板**；**IsReachable = 独立 BFS 不吃预算 + 假设阻挡参封路预检**；NavBlocker 占位 + 重建触发 + 入档口径定案；SDK Lemon.Nav script-tests |
| ⑦ | TD 模板 | **smoke-td：无头自动摆塔 10 波通关断言**（进回归链）；TdTemplateGen 重生成逐字节同源；向导分支；三塔（单体/溅射/减速）+ 经济 + 基地血量 + 胜负 |
| ⑧ | UI+图鉴 | TD 屏全走 .rml/UIDocument（建造栏/波次横幅/胜负）；**图鉴 500 条合成场 ≤3ms + arena 实耗 <64KiB**（M6b 判据④口径）；col.* 跨局回读 |
| ⑨ | 收口 | 三门禁复跑（bench-td-flow/survivor/回归 full）；真人走查清单（画地图→摆塔→10 波→图鉴）；Manual tilemap/TD 章 + build-manual 实跑；08 勾销 |

> **批⑥ 口径既定输入（r1 评审轮登记，ADR-021 后果条承接）**：① FindPath 三态（空数组不区分待算/不可达）；② IsReachable 独立于 A* 预算队列（单源 BFS 染色 O(w×h)，摆塔瞬间重建+查询高峰也同步必答）+ 假设阻挡参（封路预检语义 = 候选格尚未落塔）；③ NavBlocker 随塔 prefab 自然入档优先（FIELD_RT 仅纯运行时临时阻挡）。

## 6. 测试计划（轻量清单，细化随批文件）

- **单测**：RLE 编码/解码/坏数据；tilemap 段 roundtrip + 旧档零漂移；47 变体全掩码；流场积分正确性（手工小场期望值）+ 不可达格 + **墙边采样不穿墙夹具（r1）**；A* 最短路/不可达/预算排队 + **三态契约（r1）**；walkable 钳制滑墙。
- **哈希贡献源注记（r1）**：NavGoal/NavBlocker 零字段标记组件——流场输入确定性由 Transform2D 位置 + 组件在场承载（均已入哈希）；批①/⑤/⑥ 钉板测试命名/注释点明贡献源，防 StateHash 歧义。
- **孪生世界**：流场重建 + FlowFollower 多线程锁步（并行段契约 03 §4：帧内快照只读/写自己/意图归并）。
- **bench**：bench-td-flow 新建（09 登记 + ci-daily 留档）；bench-survivor/bench-mow 门禁不降。
- **smoke**：smoke-tile（编辑链）+ smoke-td（10 波通关）进回归链（29 → 31 步预计）；图鉴 500 条预算断言入 smoke-td 或独立步。
- **金回放**：每批三档比对；预期全段零重录（空态零字节 + 占位早退的结构性保证）；任何重录需求 = 设计漂移红旗，按 09 §7 推论显式声明。
- **真人走查**（⑨ 清单交用户窗口）：零文档画一张 TD 地图 → 摆三塔 → 10 波通关 → 图鉴收集回读；编辑器笔刷手感/幽灵预览着色/流场 overlay 观感。

## 7. 风险与缓解

| 风险 | 等级 | 缓解 |
|---|---|---|
| 编辑器笔刷交互工期（模式栈/输入仲裁从零） | 高 | ④ 最小形态 = SceneView 内笔刷态 + ImGui 占用判定（05 §3.3 一行约定），不引完整模式栈；超限拆 ④a/④b；可后移出关键链（M9.md §3） |
| 千怪 2ms 不达标 | 中 | 预算分解先行（采样 O(1)/转向纯函数并行/重建摊销）；bench 早建（⑤ 首批）；不达标 = 降采样频率/粗网格，ADR 修订口径 |
| vtable 余量收窄（72 线余 ~2） | 中 | 接口面从紧（查询合并/批量口）；超限触发 ADR-018 拆表评估（登记不恐慌） |
| 流场重建尖峰（摆塔瞬间） | 中 | 摊销 ≤4 次/秒 + 分帧重建（03 §7 既定）；尖峰单独报数观察项 |
| 素材缺口拖累模板 | 低 | 程序化 47 变体兜底（D10）；测试夹具 hermetic 不依赖素材 |
| RLE/哈希形状返工 | 低 | 批① 冻结形状 + 黄金向量；空态零字节结构性保零重录 |

## 8. 不在本段（防蔓延）

- 多层 tilemap / 逐格碰撞覆写 / 运行时改图 API（D5 裁剪，触发登记）。
- 路径 B 顶点展开渲染（D1 改判，触发再评估）。
- 椭圆笔刷 / 完整编辑器模式栈（D6 裁剪）。
- 8 邻域流场 / 加权地形代价（D2；TD 统一代价够用，ARPG 加权触发再议）。
- 波次表新编辑面（ADR-012 D2 只消费）；刷怪工厂出生带脚本（D7 维持）。
- 图鉴虚拟化（>3ms 才启动评估，M6b 判据④口径）；TD 存档续局（一局 10 波无续局刚需，Meta 收集跨局即够）。

## 9. 追认后的批⓪ 收尾动作（代码批① 开工前）

1. ✅ ADR-021 落账（2026-11-08，[ADR-021](../../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md)：D1–D10 + 数据形状 S1–S4 + 批⑥ 既定输入后果条 + Non-goals）。
2. ✅ 设计分册修订注记（2026-11-08 同批生效）：02 §3.3（路径 B → A 改判）、03 §6/§7（落地口径）、05 §2/§7（笔刷集收窄 + 面板解冻，§2/§7 两处对齐五件）、06 §2.2/§3（.tileset 形状 + collision 键不落地 + RLE 字母表改判十进制）。
3. 批① 文件建立（文件级分解，**待开工令**）。08 §0/§2 开工/追认登记 + WIP 更新已随批落账；08 §0 M9 行已补齐"自动瓦片 47 变体正确"判据（与 §2 对齐，r1）。
4. ✅ AGENTS.md 命名清单 `.tileset` 破例登记（2026-11-08 随 ADR-021 提前落账，原计划随批①；Unity 无对应，.clip/.ani 同款破例，理由 = 类型化识别 + 双击路由，.tab 先例）。

## 10. 门禁（本批 = 纯文档）

- 零代码改动（构建/测试零跑动）；文档互链无死链（M9.md ↔ 本文件 ↔ 08/03/05/06/02 ↔ ADR-012/020 ↔ demo/td-author-path）。
- D1–D10 待追认登记明确（r0 口径；**2026-11-08 已整批追认**，门禁过，见修订块 r2）；追认前批① 不动工（用户拍板纪律，M8.5 批⓪ 同款，已遵守）。