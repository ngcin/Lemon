# ADR-021：M9 Tilemap 数据模型与渲染/导航定形——路径 A chunk 烘焙 + Scene 级数据 + 4 邻域流场

- 日期：2026-11-08（M9 批⓪ 设计定形 2026-11-07 产出，评审轮 r1 修订同日；**D1–D10 用户 2026-11-08 整批追认**）
- 状态：已采纳（追认落账；设计分册修订注记随本 ADR 同批生效）。设计提案与评审过程 = [批⓪ 设计定形](../Plans/M9/2026-11-07-b0-design-and-kickoff.md)（修订块 r0/r1/r2）+ [评审快照](../Reports/2026-11-07-m9-b0-plan-review.md)；追认事件 = [DevLog](../DevLog/2026-11-08-m9-ratify-adr021.md)。
- 影响：[02-Rendering](../EngineDesign/02-Rendering-Vulkan.md) §3.3（路径改判）、[03-ECS](../EngineDesign/03-ECS-Runtime.md) §6/§7（落地口径）、[05-Editor](../EngineDesign/05-Editor.md) §2/§7（面板解冻 + 笔刷收窄）、[06-Asset](../EngineDesign/06-Asset-Pipeline-Out-of-Box.md) §2.2/§3（.tileset 形状 + RLE 改判）、[08-Roadmap](../EngineDesign/08-Development-Roadmap.md) §0/§2 M9、[AGENTS.md](../../AGENTS.md) 命名清单（.tileset 破例）、[ADR-018](./ADR-018-Script-Boundary-Vtable-Split-Placeholder.md)（槽位记账对表）、[M9.md](../Plans/M9/M9.md)（批次拆解总览）

## 背景

1. **M9 立项口径**（08 §0/§2，2026-09-30 自 M6d 后移；2026-11-07 用户开工令）：Tilemap/自动瓦片/FlowField/A*/摆塔状态机 + tower-defense 模板 + 图鉴（M6b ③e 随迁）。出口判据四条：TD 10 波通关 / 千怪走流场 CPU ≤2ms / 自动瓦片 47 变体正确 / 图鉴 500 条 ADR-008 预算内。
2. **导航零实现**：`NavigationSystem` = M2 占位（`Engine/Systems/Systems.cpp:701`，管线 #5 槽已在）；FlowField/A* 全库无代码。03 §7 设计文字（流场为主 A* 为辅/摊销 ≤4 次秒/预算 32 次帧）待落地。
3. **渲染路径 B 未实现**：RHI 管线顶点输入内固定（`Engine/Renderer/RHI.h:5` 注"路径 B 进 M6 时再扩"）；02 §3.3 原设计"地形走路径 B chunk 烘焙"是未落地条款——M9 必须定判：扩顶点管线还是走既有实例化路径。
4. **数据段预留**：`SceneArchive.h:3` "viewport/tilemap/RLE 段 M6 扩展"未实现；06 §3 已有 `"tilemap":{terrain,collision}` RLE 草案（yami base64 风格字母表）。
5. **#L39 触发线**：World 通道聚合 hub 按值持 8+ 非 ECS 通道（RtUi/Cards/Clips/Controllers/Fx/Saves/Tables/Tweens/Audio 族），触发条件 = M9 新增第 9 通道（08 债表）——tilemap/导航数据落位必须避开或触发改债。
6. **消费面全齐**：WaveDirector 16 波组件（ADR-012 D2 波次留组件）；塔作者路径 = prefab + 脚本字段（ADR-020，demo/td-author-path 已进回归链）；RmlUi + UIDocument + theme token/dp（M6b ③a–③d-2）；`Save.Chan.Meta` 收集键 `col.<id>.state/count`（06 §10）；`UI.SetItems`（图鉴机制）。
7. **编辑器现状**：无笔刷/模式栈实现（05 §3 三件套尚在设计面）；TilePalette 在 M4 面板冻结名单（解冻先例 = AnimationEditor，M6a 批②）；05 内部笔刷清单不一致（§2 面板表五件 vs §7 六件含椭圆）——本 ADR 统一五件口径。
8. **vtable 余量**：60 槽，ADR-018 拆表线 ≥72，余量 12；M9 SDK 面预计 +10 槽（60→~70），余量收窄至 ~2——接口面从紧（查询合并/批量口）。
9. **素材缺口**：yami-dungeon（MIT）无 tileset；06 §7 "地面 2 风格 + 自动瓦片全套变体"未入库。
10. **基线**：回归 full 29 步 / 单测 35,364（绊线 35,000）/ script-tests 2,063 / 组件 id 至 33 / 系统 21 / 金回放三档（m8b5 sim 双档 + m8b1 script）——全段零降级与零重录预期对表。

## 决策（D1–D10，2026-11-08 整批追认）

### D1 Tilemap 渲染 = 路径 A chunk 烘焙精灵实例（02 §3.3 改判）

- 16×16 tile/chunk → 烘焙为精灵实例段（每 tile 一 quad，走既有实例化合批管线）；**脏 chunk 才重建**（编辑落笔/装载），重建上传 ≤4 chunk/帧防尖峰（02 §5 口径平移）。
- 排序：地形 chunk 走专属 sortingLayer + orderTier 垫底（M8 批⑤ orderTier 先例）；批② 实测钉板。
- 编辑器 SceneView 与运行时**同一提取路径**（05 §7 "编辑器不另做预览路径"纪律）。
- **理由**：TD 地图 40×24 ≈ 960 quads ≪ bench-mow 10 万实例基线——路径 B 的带宽收益在 2D 模板规模不成立，省一套顶点管线基建。**备选**（路径 B 顶点展开）转触发登记：tilemap 实例量实测成渲染热点再评估（M9.md §5 债表）。

### D2 FlowField = 4 邻域 BFS 积分场 + 双线性采样平滑

- 目标 = NavGoal 实体格（多目标 = 多源 BFS）；积分场 u32 距离（不可达 = UINT32_MAX；2026-11-10 review 去饱和，原 u16 见修订注记）；每格方向指向最小积分邻居（平局按固定邻域序 N/E/S/W，确定性）。
- FlowFollower 双线性采样四格方向 → 归一 × speed 写 Velocity；对角移动由采样平滑涌现。
- **墙边采样不穿墙**（评审 r1 D2 附议）：双线性合成不得产生指穿墙向量的净位移——权重排除墙格或 Movement 钳制兜底，机制批⑤ 定，夹具单测钉板。
- 重建触发 = goal/blocker/terrain 变更，摊销 ≤4 次/秒（03 §7 既定）；场为派生缓存不入档不独立入哈希（输入已入哈希，重建确定性孪生单测钉住）。
- **备选**（8 邻域）不取：对角穿角需额外规则，成本不抵收益。

### D3 数据落位 = Scene 级 TilemapData（避 #L39）

- `TilemapData`（网格 + tileset 快照 + walkable 派生 + chunk 缓存 + NavField 派生缓存）挂 **Scene**——随换场清天然正确；**不新增 World 通道**，#L39 不触发。
- StateHash：**有 tilemap 才入哈希流**（空态零字节 ⇒ 三金档逐位不变，零重录结构性保证）；入哈希面 = w/h/cell/tileset guid/tiles 展开序。
- **备选**（World 第 9 通道）不取：触发 #L39 改债且换场语义绕；（ECS 组件）不取：大网格非 POD 小 vector 组件模型，06 §3 草案本就是场景顶层段。

### D4 千怪 2ms 口径 = bench-td-flow

- 1000 FlowFollower @ 64×64 场；**NavigationSystem 净时（采样+转向）+ 摊销重建 ≤2ms/帧**；周期移目标触发重建；多线程/单线程双档（09 登记 + ci-daily 留档）。
- 重建尖峰单独报数（≤8ms 观察项，不进均值门禁）——比 08 原文更严格的显式口径。

### D5 单层 terrain + 碰撞派生（多层裁剪）

- 场景 tilemap 段只存 terrain 网格；**walkable 派生自 tileset.solid**（装载/编辑期重算）；06 §3 草案 `collision` 独立键**不落地**。
- 多层/逐格碰撞覆写/运行时改图 API 裁剪（Non-goals），触发登记。
- 地形钳制 = 网格直查 + Movement 滑墙（批②）；03 §6 "合并静态矩形（duality 扇区）"留触发登记（网格直查成热点再立 ADR）。

### D6 笔刷五件 + TilePalette 面板解冻

- 工具集 = **笔刷/矩形/洪水/取色/擦除**；**椭圆裁剪**（05 §7 原六件清单收窄，§2 面板表本就是五件——两处对齐）。
- TilePalette 解冻一件（AnimationEditor M6a 批② 先例；面板集冻结其余不动）；AssetBrowser 双击 .tileset 打开（05 §5 双击通道先例）。
- 编辑器最小形态 = SceneView 内笔刷态 + ImGui 占用判定（05 §3.3 一行约定），不引完整模式栈；Undo = 笔画区域快照 + 连续拖拽合并。

### D7 刷怪工厂出生不解析脚本 = 维持（M8.5 批⑥ 拍板不动）

- TD 怪 = 纯 C++ 组件（FlowFollower/Health/Mover），Death 事件 → C# 经济/收集订阅；塔运行时摆放 = `Instantiate.Prefab(AssetRef)`（解析 scripts[]，ADR-020 已验证通道）+ NavBlocker 占位。
- M9 无规模化"出生带脚本"需求触发；候选登记保留。

### D8 TD 波次 = WaveDirector 组件消费（ADR-012 D2 既定）

- 波次数据留场景组件数组段（16 波 ×4 条目，Inspector DrawArraySeg 可编辑）；零新编辑面。表驱动波次 = 用户项目自选（svr-test WaveTableLoader 先例），模板不演示。

### D9 M8/M8.5 真人走查窗口与 M9 并行

- 走查不设期不阻塞 M9（开工令隐含，WIP 原"P0 全过才轮 M9"口径改判）；窗口先到则代码批让路（M8.5 批① 同款排序）；门禁数字交叉污染按 A/B 归因先例。

### D10 tileset 素材 = CC0 优先 + 程序化兜底

- CC0 素材入库随③/⑦ 批（THIRD_PARTY 登记）；**测试夹具必须程序化 47 变体**（hermetic，不依赖外部素材）。

## 数据形状（冻结；变更走修订注记）

### S1 `.tileset` 资产（新类型；命名破例见后果）

```json
{ "schemaVersion": 1, "name": "ground", "cell": [32, 32],
  "tiles": [ { "sprite": "<16位hex guid>", "solid": false, "group": 0 } ],
  "autotile": { "group": 1, "maskToTile": [ /* 256 项：8位掩码 → tiles 下标 */ ] } }
```

- `tiles[]` 下标 = 场景 RLE 瓦片号；`sprite` = 精灵 GUID 真源（06 §2.1，装载期解析 spriteId）；`solid` = 碰撞标志；`group` 0 = 不参与自动瓦片，同组邻居 = 连通。
- 自动瓦片 = 8 位邻居掩码（N/NE/E/SE/S/SW/W/NW）→ `maskToTile[256]` 查表（47 变体 = 256 掩码等价类压缩；表外置数据，Editor-RPG2D Group+friends 参照，05 §11）；落笔重算 = 笔画格 + 8 邻（3×3，dirty-rect duality 思想）。
- 导入校验：tiles ≤4096 / sprite guid 悬空红字 / maskToTile 恰 256 项值域合法（坏档拒载不炸）。`AssetType` 尾加 `Tileset`（字符串名序列化口径核对，ADR-012 后果条先例）。

> **2026-11-09 修订注记（M9 批④ D-④g）**：S1 增**可选** `"empty": <tiles 下标>`
> （缺省 = 无空瓦；值域 `< tiles.size()`，越域整档拒载）——编辑器擦除工具的明确
> 落点。增量键对旧档零感知；样例 `autotile-ground` 增 48 号透明空瓦（solid=true、
> group=0）+ `"empty":47`。解析/序列化（`SerializeTilesetJson`）/`TilemapData`
> 快照（`emptyTile`，`UINT32_MAX` = 无）随批④ 落地。

### S2 场景 tilemap 段（增量键，schemaVersion 维持 2）

```json
"tilemap": { "w": 40, "h": 24, "cell": 32, "tileset": "<guid hex>", "tiles": "<RLE>" }
```

- 无键 = 无 tilemap（旧档零漂移，M8.5 fields 同款增量先例）。
- **RLE codec**（引擎 C++ 单源，编辑器/运行时/测试共用）：十进制文本 `次数x值;次数x值;…`（单例省 `1x`）——**字母表改判**：06 §3 草案 yami base64 风格（`~MC#Ae`）不取，diff 友好优先。解码校验展开长度 == w×h、值域 < tiles 数，越界拒载红字。黄金向量单测批① 冻结。

### S3 运行时结构与新组件

```cpp
struct TilemapData {           // Scene 持有（D3）
    uint32_t w, h, cell;
    uint64_t tilesetGuid;      // 装载期解析 → spriteId/solid/group 快照
    std::vector<uint32_t> tiles;
    std::vector<uint8_t> walkable;   // 派生 !solid
    // chunk 缓存（16×16，脏标记）+ NavField 派生缓存住此
};
struct NavField {              // 派生，不序列化
    std::vector<uint32_t> integration;  // UINT32_MAX = 不可达（2026-11-10 review：u32 去饱和）
    std::vector<Vec2> dir;
    uint64_t epoch;
};
```

- 新组件三件（注册表尾加 id 34–36，Inspector/序列化零编辑器代码）：`FlowFollower{float speed;}` / `NavGoal{}`（标记+Transform=目标）/ `NavBlocker{}`（标记+Transform=阻挡格）。
- **空标记哈希贡献源**（评审 r1）：NavGoal/NavBlocker 零字段——流场输入确定性由 Transform2D 位置 + 组件在场承载（均已入哈希）；钉板测试命名/注释点明。
- **NavBlocker 入档口径**（评审 r1 复审修正）：随塔 prefab 携带 = 普通注册组件**自然入档**（编辑态预摆塔装载后阻挡不丢）；FIELD_RT（入哈希不入档）仅纯运行时临时阻挡，批⑥ 定案。
- `NavigationSystem`（#5 占位填真）：无 NavField/无 FlowFollower = 早退（既有场景逐位不变）；有则采样写 Velocity。

> **2026-11-09 修订注记（M9 批⑤ D-⑤e）**：新增三组件（id 34–36）在**池空时
> 组件名不入 StateHash**（`ComponentMeta.hashWhenEmpty=false`，既有组件默认
> true 逐位不变）——否则登记组件名本身会让全部场景哈希漂移、金档必重录，与
> 本 ADR「零重录结构性保证」冲突。组件在场时名 + 实体 id 照常入流。另冻结
> 建场补充语义：solid 目标格仍作 BFS 源（基地可占不可走）；被 NavBlocker 阻挡
> 的目标格不产场；方向只要求四邻 integration 更低（solid 目标格可被指入，
> Movement 钳制吸收）。落地记录 = [批⑤](../Plans/M9/2026-11-09-b5-flowfield.md) +
> [DevLog](../DevLog/2026-11-10-m9-b5-flowfield.md)。

### S4 SDK 面（vtable 尾加 ~10 槽，60→~70）

- `Lemon.Tilemap`：Width/Height/CellSize、GetTile(x,y)、IsWalkable(x,y)、WorldToCell/CellToWorld（查询合并批量口，防槽位膨胀）。
- `Lemon.Nav`：SampleFlow(worldPos)→Vec2、FindPath(from,to)（**三态**，见后果③）、IsReachable(from,to[,假设阻挡格])（**独立 BFS**，见后果③）、SetDirty()。
- 编辑面写笔刷不经 SDK（编辑器 C++ 直写 + Undo）；运行时改图 API 不做（Non-goals）。

## Non-goals（防蔓延，批⓪ §8 追认口径）

多层 tilemap / 逐格碰撞覆写 / 运行时改图 API；路径 B 顶点展开（触发登记）；椭圆笔刷 / 完整编辑器模式栈；8 邻域流场 / 加权地形代价；波次表新编辑面（ADR-012 D2 只消费）；刷怪工厂出生带脚本（D7）；图鉴虚拟化（>3ms 才评估）；TD 存档续局（Meta 收集跨局即够）。

## 后果

- **正面**：零重录结构性保证（空态零字节 + 占位早退）；#L39 不触发；消费面全齐（波次/塔作者路径/UI/收集键）零新基建类别；模板关键链与编辑器作者工具解耦（③④ 可后移）。
- **负面/边界**：vtable 余量收窄至 ~2（ADR-018 线 72）——超限即启动拆表评估；路径 A 实例量上限留触发登记；RLE 字母表与 06 §3 草案分叉（修订注记已落，防后人对照困惑）。
- **③ 批⑥ 口径既定输入（评审 r1 P2③ + 复审加固，本 ADR 冻结为批⑥ 设计约束）**：
  1. **FindPath 三态契约** = 成功/不可达/待算——空数组不区分"超预算下帧重试"与"真不可达"；返回形状批⑥ 冻结，三态语义不破。
  2. **IsReachable 独立于 A* 预算队列** = 单源 BFS 染色 O(w×h)，摆塔瞬间（重建+查询高峰）同步必答；**带假设阻挡参**——防封路是假设语义（候选格尚未落塔，当前网格可达性答不了"落了会不会封死"）；目标 = NavGoal 时当前网格可达性可读积分场 O(1)，但假设阻挡预检必须新鲜 BFS（摊销场可能滞后），用户动作频率下 O(w×h) 可接受。
  3. **NavBlocker 随塔 prefab 自然入档优先**（S3 口径）；FIELD_RT 仅纯运行时临时阻挡。
- **命名破例登记**：`.tileset` = Unity 无对应扩展名（.clip/.ani 同款破例；理由 = 类型化识别 + 双击路由，.tab 先例）——AGENTS.md 命名清单随本 ADR 登记。

## 后续动作（本 ADR 生效时完成）

- [x] 设计分册修订注记：02 §3.3（D1 改判）/ 03 §6/§7（D2/D3/D5 落地口径）/ 05 §2/§7（D6 解冻+五件两处对齐）/ 06 §2.2/§3（S1/S2 形状 + RLE 改判）
- [x] AGENTS.md 命名清单 .tileset 破例登记
- [x] 08 §0/§2 M9 追认状态 + M9.md/批⓪ 卡片修订块 r2 + WIP
- [x] 批① 开工（文件级分解建批文件；RLE codec + .tileset 资产 + tilemap 段 + StateHash 空态零字节）—— ✅ 2026-11-08 收批；批①–⑤ 均已收批，进度见 [M9.md](../Plans/M9/M9.md)

### 2026-11-10 修订注记（review 修复 + 排期重排）

- **积分场 u16 → u32**：D2/S3 原定 u16（65534 饱和）。实测饱和区四邻积分相同 → `dir` 全零 = 远处单位**停住**（批⑤ DevLog 旧记「方向可能非最优」属低估），且 `kTilemapMaxDim=1024²` 允许大图、ARPG 是目标品类 → 改 u32、不可达 `UINT32_MAX`、无饱和；600×256 蛇形迷宫（路径 ≈76672）夹具钉板。S3 代码框已同步。
- **NavInputs 规范化**：`NavSignature` / `BuildNavField` 内部排序去重，`NavInputs` 不再要求调用方有序（`BlockedContains` 的 binary_search 前提由入口保证）；正常路径零分配、mix 序列逐位不变，金回放零漂移。
- **S4 `Lemon.Nav` 挂起**：批⑥ 的 A*/FindPath/IsReachable SDK 面**没有 TD 模板消费者**（怪全走 FlowFollower 流场），且 vtable 63 距拆表线 72 仅 9 槽；批⑦ 改用生成器固定建造台 + 预铺开放通道防封路。S4 SDK 面与「后果③」FindPath 三态契约**保留为设计登记，但不在 M9 关键链实施**；未来出现真实消费者（如 ARPG 单体寻路）再按该契约开工。[批⑦ 批文件](../Plans/M9/2026-11-10-b7-td-template.md)
### 2026-11-27 修订注记（[ADR-026](./ADR-026-Sprite-Sort-Exact-Order.md) 排序改版 / [ADR-027](./ADR-027-Tilemap-Layers.md) 多层瓦片地图，用户同日拍板）

- **D5 推翻**：「多层 / 逐格碰撞覆写 / 运行时改图 API 裁剪」的触发条件已满足——多层瓦片地图立项（M12 批③–⑥；批③ 数据面 ✅ 2026-11-28，[DevLog](../DevLog/2026-11-28-m12-b3-multilayer-data.md)）。`TilemapData` 原位演进为 `layers[]`，`Scene::Tilemap()` 不变；逐格碰撞覆写与运行时改图 API 仍不做（ADR-027 D13）。
- **D1 排序句修订**：「地形 chunk 走专属 sortingLayer + orderTier 垫底」改为地形 / 图层渲染实例带普通 order，与其他精灵同规则（ADR-026 D5）。现网地形 order = −32768 数值不变。（排序本体已随 M12 批① 落地 2026-11-28：地形垫底只由 order 决定，[DevLog](../DevLog/2026-11-28-m12-b1-exact-sort.md)。）
- **D6 擦除落点修订**：擦除不再依赖 tileset 的空瓦，改为写入「未画」哨兵 `kNoTile = UINT32_MAX`，恒可用（ADR-027 D4）。`td-autotile` 这类「空瓦 = 墙」的 tileset，作者流程变为先洪水填墙再刻路面。
- **S1 `empty` 键**：降为遗留键，照读但不再有任何行为；「设为空瓦 / 清除空瓦」入口移除。
- **S2 段形状**：场景 schemaVersion 2 → 3，单层段包成 `layers[0]`（ADR-027 S2）；v2 档迁移后画面与碰撞不变。
- **S3 结构 / S4 SDK 面**：以 ADR-027 S1 / S4 为准（`tilemapInfo` 增 `layerCount` 出参、`tilemapGetTile` 增 `layerId` 参数、新增 `tilemapLayerId`；vtable 61 → 62）。
- 两份 ADR 均为**已采纳、待实施**；实施进度以 [M12.md](../Plans/M12/M12.md) 为准。

### 2026-11-28 修订注记（[ADR-029](./ADR-029-Dual-Grid-Terrain-Layers-And-Sheet-Tilesets.md) 双网格地形层 + 整图瓦片集，用户拍板 D1–D5「按推荐」）

- **「瓦片为真值、单 tileset 单 autotile 组」的模型（S1/S2/D5）由 ADR-029 增补「地形层」**：场景 tilemap 段新增地形层种类（每格存地形 id 真值 + 双网格 16 瓦显示派生）；瓦片层（存具体瓦下标）语义保留用于手摆装饰（ADR-029 D1/D3/D8）。
- **47 类自动瓦冻结**：不删、不扩展、不投入 UI；触发复评条件 = 出现硬边直角的自动地形需求（ADR-029 D1）。
- 实施进度以 [M14.md](../Plans/M14/M14.md) 为准。
- **Non-goals 的「逐格碰撞覆写 / 运行时改图 API」的阻挡部分由 ADR-029 D11 放开（2026-11-29）**；运行时写地形 / 瓦片与分块加载仍不做（触发登记）。
