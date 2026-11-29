# C2 — Lemon 引擎瓦片地图引擎侧现状与约束盘点（只读审计）—— 之二：渲染、约束、性能与债务

> **归档注**：调研日期 2026-11-28 · 执行者 = GLM-5.3-Flash 只读调研子智能体 · 性质 = 一次性快照，产出后不再更新；正文逐字保留，行号为 2026-11-28 工作区实测（日期/范围前言见[之一](./2026-11-28-tilemap-research-c2a-engine-data-autotile.md)开头）。
> 原始临时路径：`/tmp/lemon-tilemap-research/C2-lemon-tilemap-engine-data-audit.md`。原文超 ~30KB，按 `docs/README.md` 拆分口径分两档：**本档 = 之二「渲染、约束、性能与债务」（§5–§11、未取证）**；之一 = §1–§4（[数据面与自动瓦机制](./2026-11-28-tilemap-research-c2a-engine-data-autotile.md)）。
> 章节号沿用原文编号，文内「§N」互引以两分合读为准。五路调研总纲与索引：[2026-11-28-tilemap-authoring-research.md](./2026-11-28-tilemap-authoring-research.md)。

## 5. 渲染

- **chunk 与预算**：16×16 tile/chunk（kTilemapChunk，Tilemap.h:24；chunksX/Y = ceil，Tilemap.h:88）；脏判定 = 逐层 `chunkEpoch[ci] != c.epoch` 或层 order 变化（SceneExtractor.cpp:156-160）；重建预算 = 4 chunk/帧（kChunkRebuildBudget，SceneExtractor.cpp:19），层序优先、chunk 下标序（确定性）；失效态（指针/gen/层数变化）统一销毁重烘（:122-131）。
- **烘焙流程**：跳过未画哨兵与越域（:172-173，越域=防御）+ 悬空 spriteId/无效精灵（:174-175）；每瓦 `rm.Create{sortingLayer=0, order=layer.order, flags=0}` + `CellCenter` 世界坐标 + `cell/spr.widthPx` 缩放 + `SnapPrev`（:177-192）；disabled/unresolved 层不烘焙（:141-149）。**瓦 quad 中心锚定、位置在烘焙期算死**（SetAll 推送），之后每帧零瓦级成本。
- **spriteId→图集页**：dev 态（编辑器 Play / lemon-game 裸项目）TextureStore **一 PNG 文件一页**（AtlasStore.h:3-6 头注），页上限 = kAtlasSlotCeiling=245（Atlas.h:33；顶部 245..251 保留 FX/sceneRT/lightRT，TextureStore.cpp:65-72）——G3 的「纹理页约 240」由此来。打包态：LAT1 单图集（`<root>/.lemon/baked/atlas/atlas.baked`，4096 虚拟页 shelf 装箱、gutter 2px、RAW RGBA8 零解码；AtlasBake.h:1-13），spriteId 记账在 manifest、几何在 LAT1，切片子矩形装载期从 .meta 重派生（AtlasStore.h:10-18）。
- **G2 与瓦片渲染**：G2 =「瓦片必须一瓦一张 PNG，不能引用切片格子」（M9 q2 批文件：166）。机制根因：`.tileset` 的 sprite 是**文件 guid**，`FindSprite(guid)->spriteId` = 整图号（PlayCaches.cpp:333-334；IndexedEntry.spriteId 语义 AssetIndex.h:62）；切片号（sliceBase+cell 连号，AssetIndex.h:63-67, 92-95）只有 SpriteRenderer 走 SpriteRefs 归一消费（SpriteRefs.cpp:14-39）。**整图瓦片集（增量 a）要落地必须给 .tileset/解析链增加切片通道**（tileset 段带网格参数 → cell → sliceBase+cell），涉及 TilesetAsset 解析/校验 + PlayCaches 快照 + LAT1 切片派生（后者已支持：AtlasStore.h「.meta 网格切片子矩形派生」）。
- **G3** =「精灵键表 64 槽、纹理页约 240，未实测」（M9 q2 批文件：167）；q2 处置 = 瓦种类限 ≤24（:86,105）。精灵键表上限在 Renderer Renderable 侧，纹理页 245 见上。
- **半格偏移显示是否可行**：提交路径上位置唯一计算点 = chunk 烘焙期的 `tm->CellCenter`（SceneExtractor.cpp:185-186）+ SetAll 推送（:187-191）→ **每瓦位置本就在烘焙期独立计算，加常数半格偏移不动提交结构，可行**。真正的硬约束在数据面：显示格 (W+1)×(H+1) 与 TilemapData 共享 w/h 冲突——层 tiles 长度被断言 == w×h（PlayCaches.cpp:285-286）、RLE 解码长度 == w×h（SceneArchive.cpp:614-620）→ 显示网格**进不了 TilemapLayer**，要么独立结构要么烘焙期派生。
- **Y 排序**：现状瓦实例 flags=0（无 kSrYSort）、sortingLayer 0（SceneExtractor.cpp:180,184）；kSrYSort 只在精灵通道消费（:74）。ADR-027 D13 明确「图层与精灵按 Y 混排」= 不做，触发登记（:101）。注意 chunk 烘焙含 order 比对缓存（:158-159），若瓦参与逐帧变化的 Y order 会击穿该缓存——现状不支持，属登记项。

---

## 6. 碰撞/寻路

- **walkable 合并**：一格可走 = 所有「collision ∧ enabled ∧ resolved」层在该格非 solid 且非哨兵（`RebuildMergedWalkable`，Tilemap.h:133-154；资格判据 `ParticipatesInCollision` :75）。整图一份；真变才 bump collisionEpoch（:147-152）。单格重算 `RecomputeWalkableAt`（:158-178）由落笔事务/Undo 逐格调用。
- **Movement 钳制**：`collisionActive` 才启用；轴分离滑墙（X 先 Y 后固定序）、点语义、图外=阻挡；无碰撞层（含全降级）= 旁路零成本（Systems.cpp:1088-1131，注释 :1091-1094）。
- **NavBlocker**：组件（id 34-36 族）；Transform 所在格收集进 NavInputs.blockers（NavField.h:23-29）；被阻挡的目标格不产场（ADR-021 S3 修订注记）。入档口径：随 prefab 自然入档，FIELD_RT 仅纯运行时临时阻挡（ADR-021 S3 注记）。
- **流场重建门控**：`NavSignature` = FNV64(w/h/collisionEpoch/goals/blockers)——地形内容变更通过合并碰撞面代数传导，不做逐字节哈希（NavField.h:31-35）；NavigationSystem 首建即时、变更走摊销窗 ≤4 次/秒（kRebuildIntervalTicks，Systems.cpp:833-850）；目标全消失清场不重建（:821-831）。改非碰撞层/拖序/重命名不触发（PlayCaches.cpp:352-355 注释 + M12 b4 运行时验证）。
- **碰撞格与世界格/显示格关系**：碰撞格 = 世界格（w×h 行主序，与渲染格同网格同 CellCenter 口径，Tilemap.h:214-218）。**对双网格：碰撞留在世界格所需的全部条件 = 显示层不参与合并碰撞**（collision=false 即被 ParticipatesInCollision 排除，Tilemap.h:75），世界格碰撞由真值（地形 id 或现有瓦层）驱动 walkable；NavSignature/Movement 面零改动。

---

## 7. SDK 面（Lemon.Tilemap）

| 槽（vtable 序） | 签名 | 语义/降级 | 处 |
|---|---|---|---|
| tilemapInfo | `(int32_t* w,h,cell,layerCount)` | 1=至少一层已解析（四参出）；0=无图/全失败/空宿主 | ScriptHost.h:214-215；实现 ScriptHost.cpp:638-648 |
| tilemapGetTile | `(x, y, layerId)` | 瓦片号（tileset 下标）；-1=无图/未解析/未画/越界/无此层；layerId 0=数组首层 | ScriptHost.h:216-217；ScriptHost.cpp:649-658 |
| tilemapIsWalkable | `(x, y)` | 1=可走/0=墙·图外；无图/全失败=1（引擎钳制旁路口径） | ScriptHost.h:218；ScriptHost.cpp:659-664 |
| tilemapLayerId | `(const char* name)` | 稳定 layerId（1 起）；0=无此层/空名/空宿主 | ScriptHost.h:219；ScriptHost.cpp:665-671 |

- C# 封装：NativeApi.cs:90-93（委托）+ :542-571（TilemapInfo/GetTile/IsWalkable/LayerId，空判降级与 C++ 口径一致）。仓内消费者：TestScript.cs 与 combat-test/CombatDirector.cs（ADR-027 背景 6）。
- **运行时改图：没有 setTile**（grep 零命中；ADR-021 Non-goals :143-145、ADR-027 D13 :100）。编辑器落笔不经 SDK（ADR-021 S4 :141）。
- **加槽约束**：vtable 62，拆表线 72，余量 10（ADR-027 D9 :75；表尾追加约定 ScriptHost.h:209-213）；中段删槽先例 = uiCards/uiCardPick 退役（ScriptHost.h:84-85）。ADR-021 修订注记曾因「vtable 63 距 72 仅 9」挂起 Lemon.Nav（:168）——加槽决策一贯从紧。

---

## 8. 确定性与兼容

- **StateHash 覆盖面**：组件面（hashWhenEmpty=false 池空不入流，StateHash.cpp:76-78）+ tilemap 面 = w/h/cell/layerCount + 逐层 collision/enabled/tilesetGuid/tiles **原始字节**（:89-102；状态基非序列化基，同网格异 RLE 必同哈希）。图层名/order/id/锁不入。空图零字节 = 无 tilemap 金档逐位不变。
- **金回放依赖**：StateHash 是回放对账面 → tiles 原始字节任何变化（含变体瓦变化）都改变哈希。自动瓦重算发生在**编辑态**（不入回放；编辑产物随场景档进金档基态）。
- **逐层降级**：tileset 查无/不可读/解析失败/瓦号越域 = 单层拒载（resolved=false，不渲染不碰撞，红字带层名，PlayCaches.cpp:284-328）；缺 tileset 的碰撞层按全可走（ADR-027 D6 :53-58）；无任何已解析层时钳制旁路（Systems.cpp:1093-1096）。
- **派生显示瓦若在装载期计算，需注意**（现仓同类先例 = walkable/chunk 派生）：
  - 纯函数：输入只有（地形/瓦数据 + tileset 快照），无环境/时钟/线程依赖（NavField「重建确定性由孪生单测钉住」先例，Tilemap.h:33-36）。
  - 无浮点：位置换算里的 floor(wx/cell) 只在查询面；装载期派生应走整数格算术（双网格偏移 = 固定半格，放渲染期 CellCenter 处）。
  - 稳定序：遍历按数组序/下标序（提取器「层数组序 + chunk 下标序」纪律，SceneExtractor.cpp:112-114）；掩码类查表须冻结常量（AutotileCanonicalMasks 先例）。
  - 派生结果不入档不入 StateHash（Tilemap.h:6 头注）；失败态安全（降级层不参与派生）。

---

## 9. 性能事实

出处：`docs/DevLog/2026-11-28-m12-b4-multilayer-render-collision.md` §4 表（:40-48）与 §5（:52-64）；结论并入 ADR-027 D12 追记（ADR-027:96）。夹具 = headless `Samples/bench-tilemap-layers`（空图集 + 全图铺满最坏成本 + 无剔除）。

| 地图 | 层数 | 稳态提取（场景侧） | 稳态包级（全量） | 视口剔除后 | 首铺帧数（4 chunk/帧） |
|---|---|---|---|---|---|
| 96²×3 | 3 | 0.089ms | 0.83ms | 0.53ms | 27 帧（≈0.45s） |
| 128²×3 | 3 | 0.22ms | 1.93ms | 1.35ms | 48 帧（≈0.8s） |
| 256²×3 | 3 | 0.96ms | 9.87ms | 5.55ms | 192 帧（≈3.2s） |

- 瓶颈判断：场景侧 chunk 扫描随层数线性且便宜；**包级成本随已烘瓦数走**（准备段扫全部槽位），视口剔除只省可见包输出不省准备段（DevLog :53,79）；首铺帧数随层数线性（预算固定 4）。
- 登记触发（ADR-027 D12 追记 :96）：已烘瓦数 >64k → 预算放大（4×层数，上限 16）；准备段 >2ms/帧 → 视口外 chunk 跳过准备（同批实测 128²×3 可省 0.58ms、256²×3 4.32ms），仍不够再视口流式。
- **双网格显示格量级估算**：(W+1)×(H+1) ≈ W×H + W + H + 1：
  - 128² 真值 → 显示 129² = 16,641 格（+1.6%，65 chunk vs 64）；
  - 256² 真值 → 显示 257² = 66,049 格（+0.8%，289 chunk vs 288；单此一层已越过 64k 首铺触发线——若显示层按 chunk 烘焙，首铺 73 帧；预算/视口触发评估按此量级起算）。
  - 参照：上述数字为每层成本；双网格显示层 = 多出的一个等效层（×(1+1/层数) 的量级）。

---

## 10. 债务登记摘录（瓦片地图相关，全量）

| 条目 | 出处 | 状态 | 触发条件 |
|---|---|---|---|
| G2 瓦片必须一瓦一张 PNG，不能引用切片格子（TilesetAsset.h） | docs/Plans/M9/2026-11-26-q2-combat-scene-validation.md:166 | 未清（q2 以离线切图脚本绕过） | 整图瓦片集（增量 a）立项即正面撞上，需 .tileset 切片通道 |
| G3 精灵键表 64 槽静默丢弃、纹理页约 240，未实测（Renderable.h/RHI.h） | 同上 :167（另 :86,105） | 部分实测（纹理页 = kAtlasSlotCeiling 245 顶保留段，Atlas.h:33/TextureStore.cpp:65-72）；键表 64 槽仍按约束对待 | 瓦种类增多（自动瓦 47 + 多地形）时优先复核 |
| 路径 B 顶点展开（tilemap 实例量成渲染热点再评估） | ADR-021 D1 :27；M9.md 债表 :75 | 修订登记（走路径 A） | tilemap 实例量实测成渲染热点 |
| 地形钳制合并静态矩形（duality 32×32 扇区） | 03-ECS :161,167；M9.md :22 | 触发登记 | 网格直查钳制实测成热点 |
| #L39 World 通道聚合 hub（第 9 通道触发） | 08-Roadmap:192；M9.md :23；M12.md:73 | 不触发（TilemapData 住 Scene 级） | tilemap/导航数据迁 World 通道才触发 |
| #L34 Assets↔Renderer 双向依赖 | 08-Roadmap:191；M9.md :73 | 预计不触发（spriteId/AtlasRegistry 先例） | Renderer 新增包含 Assets 类型 |
| 大图多层 chunk 首铺/准备成本 | M12.md:78；ADR-027 D12 追记 :96 | 登记未做（视口外 chunk 跳过本段不做） | 已烘瓦数 >64k → 预算 4×层数上限 16；准备段 >2ms/帧 → 视口外跳过 |
| 图层与精灵按 Y 混排（瓦片作为 Y 排序对象） | ADR-027 D13 :101 | 不做，触发登记 | 产品需要瓦片参与 Y 排序 |
| 图层选 sortingLayer | ADR-027 D3 :39、D13 :102 | 不做，触发登记 | 需要更高排序图层 |
| 命名排序图层 | ADR-027 D13 :102 | 归 ADR-026 触发登记 | 同上 |
| 图层实体化 / 逐格碰撞覆写 / 运行时改图 API | ADR-021 Non-goals :143-145；ADR-027 D13 :100；ADR-021 修订注记 :171 | 不做（D5 多层部分已由 ADR-027 推翻落地） | 需先立 ADR |
| A*/FindPath/Lemon.Nav SDK 面 | ADR-021 修订注记 :168（批⑥ 收缩后置） | 设计登记未实施 | 出现真实消费者（如 ARPG 单体寻路）；注意 vtable 余量 |
| order 失准（线上层 vs 按 Y 实体，地图高 >32767px） | ADR-027 D3 :36 | 触发登记 | 地图格数×cell 高超 32767px → order 缩放/加宽 |
| 手动导航区域笔刷 | 03-ECS :177 注 | 不做 | ARPG 需求触发 |

---

## 11. 约束清单（按三类增量）

### (a) 整图瓦片集（一张图 + 网格参数当瓦片库）

- **必须遵守的既有契约**：`.tileset` schemaVersion 恒 1（TilesetAsset.cpp:34-36）；`tiles[]` append-only 契约原文（TilesetAsset.h:54-59）——下标即场景档瓦号，中段插删静默改坏地图；上限 4096 瓦/格 ≤256；sprite = 16 位 hex 非零 guid；G2 现状 = 切片格子不进 .tileset；G3 页/键表上限；打包态切片派生依赖 .meta 网格声明（AtlasStore.h:17-18）。
- **要改的文件/函数**：`TilesetAsset.{h,cpp}`（tileset 增网格切片声明或 tile 条目带 cell 序号 + 解析校验）、`PlayCaches.cpp` ResolveTilemap 快照（spriteId 从整图号改为 sliceBase+cell 连号，AssetIndex.h:92-95 `SliceSpriteId` 现成）、packager/LAT1 侧核对切片记账、编辑器 TilePalette 瓦格预览。**若一张 64×64 图 = 4096 瓦恰好打满 kTilesetMaxTiles**，大图需同步评估上限。
- **不能碰**：场景档 tiles 下标语义与 StateHash 面（tiles 原始字节）；已有样例/金档零重录；`AppendTile` 通道语义。

### (b) 双网格地形层（dual-grid）

- **必须遵守**：显示格 (W+1)×(H+1) **不能塞进 TilemapLayer**（长度断言 PlayCaches.cpp:285-286 / RLE 长度校验 SceneArchive.cpp:614）；派生显示瓦不入档不入 StateHash、装载期推导须纯函数/无浮点/稳定序（§8）；显示层若建模为层则 collision=false（Tilemap.h:75）；ADR-027 D13 不做清单（图层 sortingLayer、按 Y 混排、运行时改图、逐格碰撞覆写）与 SDK 只读面（无 setTile）；与 47 类规则共存时互不干扰——autotile 快照按层局部（Tilemap.h:67-69），双网格层可用自己的 N 瓦映射不走 maskToTile。
- **要改的文件/函数**：渲染侧 SceneExtractor.cpp chunk 通道（新增派生源或在 CellCenter 处半格偏移，位置计算 :185-191）；数据面若引入地形格 = 新键/新段 + 迁移 + StateHash 面（§3.2 逐项）；碰撞面保持世界格（真值层驱动 walkable，NavSignature 门控语义不动）。
- **不能碰**：场景 v3 对现有档的零漂移（无新键旧档逐位不变）；合并 walkable 的「真变才 bump」契约（Tilemap.h:147-152）；金回放三档。

### (c) 新绘制工具（直线/矩形/填桶/吸管/图案笔刷/笔画级撤销）

- **现状核查（对总工评估最重要）**：直线/矩形/填桶/吸管/擦除 + 笔画级撤销**已经存在**（M9 批④ + M12 批⑤）：工具枚举 Select/Brush/Rect/Flood/Eyedropper/Erase（TileBrush.h:17）；PaintLine（Bresenham 防丢格 TileBrush.cpp:38-61）/PaintRect（:63-80）/FloodFill（4 邻域 :82-117）/PickTile+PickTileAcrossLayers（:119-141，跨层取色切层 ViewportPanels.cpp:340-347）；笔画 Undo = 起笔快照→收笔 DiffTiles→PushTilemapUndo→ApplyTileChanges 精确回写（TileBrush.h:5-6；EditorContext.cpp:1245-1261）。**缺的只有图案笔刷（多瓦图案 stamp）与剪贴板复制/粘贴**（grep 零命中）。
- **必须遵守**：落笔语义统一走 `AutotilePaintTile`（TileBrush.h:3；每格含 3×3 重算 + walkable 同步）；Undo 走格差分、不走 3×3 收敛（TileBrush.h:6）；Play 态禁写（EditorContext.cpp:1247）；锁/停用层禁绘制、取色仍可跨层（ViewportPanels.cpp:317-322）；擦除 = 哨兵 kNoTile（:323）；工具作用活动层（M12 批⑤a 口径）。
- **要改的文件/函数**：`TileBrush.h` TileTool 枚举 + 新纯函数（图案 stamp 建议逐格调 PaintCell，参照 Rect/Flood 先例——注意 `WriteTxn` 定长 changed_[9]/chunks_[4] 只够 3×3，TilemapAutotile.cpp:64-65，多格落笔不要扩它，按现做法每格独立事务）；`TilePalettePanel.cpp` 工具行/i18n（:28-33 先例）；`ViewportPanels.cpp` 交互分支（:335-399 结构）；`--smoke-tile` 夹具扩展。
- **不能碰**：`ApplyTileChanges` 的逐位还原语义（自动瓦层 Undo 不得触发重算）；WriteTxn 的 ≤9/≤4 事务窗口假设；`--smoke-tile` 既有十项断言。

---

## 未取证 / 存疑

1. **G3「精灵键表 64 槽」未直接开 Renderable.h 验证**（本审计只引自 M9 q2 批文件 :167 与 ADR-027 背景；键表上限的当前数值与静默丢弃行为未逐行取证）。
2. **`kRebuildIntervalTicks` 的数值**（Systems.cpp 引用但未读常量定义处；文档口径 ≤4 次/秒 @60Hz 与之相符，未见常量值本身）。
3. 双网格显示层若要走「独立数据结构」路线，Scene 挂载点/TilemapGen 失效键（Scene.h:128）如何扩展未评估（属设计题，只列了约束）。
4. LAT1 打包态下 47 变体瓦的实际装箱页号/`IsValidSprite` 行为未跑打包验证（dev 态行为已取证；AtlasStore.h 契约注释为准）。
5. 已知事实清单中「SceneExtractor.cpp:110-202 flags=0、sortingLayer 0」与实测一致，但前人给的 PlayCaches 行号偏移（:267-349 → 实际 :267-361）、StateHash（:84-100 → 实际 :89-102）等已按实际修正。
