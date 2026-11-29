# ADR-027：多层瓦片地图——分层数据 + 编辑器图层行（不实体化）

- 日期：2026-11-27（设计稿两轮：排序带版 → 精确排序版；**D1–D13 用户 2026-11-27 拍板「都按推荐」**）
- 状态：**已采纳，实施中**（数据面 = [M12 批③](../Plans/M12/2026-11-28-b3-multilayer-data.md) ✅ 2026-11-28：`TilemapLayer/layers[]`、哨兵、合并 walkable、逐层解析/单层降级、StateHash、场景 v3 + 迁移、逐层 chunk 渲染、SDK vtable 62；编辑器图层交互 = [批⑤](../Plans/M12/M12.md) 待实施）。前置 = [ADR-026](./ADR-026-Sprite-Sort-Exact-Order.md)（排序改版）。
- 影响：推翻 [ADR-021 D5](./ADR-021-Tilemap-Data-Rendering-Navigation.md)（单层裁剪）并修订其 D1 排序句、D6 擦除落点、S1 `empty` 键、S2 段形状、S3 结构、S4 SDK 面 · [03-ECS §6/§7](../EngineDesign/03-ECS-Runtime.md) · [05-Editor §7](../EngineDesign/05-Editor.md) · [06-Asset §2.2/§3](../EngineDesign/06-Asset-Pipeline-Out-Of-Box.md) · [04-CSharp](../EngineDesign/04-CSharp-Scripting.md) · [Manual 15](../Manual/15-tilemap.md) · [ADR-018](./ADR-018-Script-Boundary-Vtable-Split-Placeholder.md)（槽位 61 → 62）
- 设计稿：[`docs/TilemapLayers/`](../TilemapLayers/build-prototypes.mjs)（`prototype-{overview,hierarchy,tile-palette,inspector-layer}.svg`，生成器零依赖）

## 背景

1. **现状**：`Scene` 持有单份 `TilemapData`（`Engine/ECS/Tilemap.h:40`），整图一个 tileset；「空」= tileset 的可选 `empty` 瓦，没有「未画」状态；新建地图整图填空瓦（`TilePalettePanel.cpp:138`）；擦除工具在 tileset 没定义空瓦时禁用（`:731`、`ViewportPanels.cpp:315`）。
2. **`empty` 瓦是普通瓦，可以是墙**：`demo/td-test/Assets/td-autotile.tileset` 的 `empty: 47` 是全表唯一 `solid: true` 的瓦——新图生下来全是墙，擦除等于补墙。
3. **空瓦格照样建渲染实例**：chunk 烘焙只跳过越域和悬空 sprite（`SceneExtractor.cpp:139-166`），一层的成本随地图面积走，不随已画格数走。
4. **tileset 级失败 = 整图不渲染不碰撞**（`PlayCaches.cpp:264-301`）；瓦号越域 = 整图拒载（`:302-310`）。
5. **叠放受排序契约约束**：图层要垫在实体下或盖在实体上，必须独占实体到不了的档位（见 [ADR-026 背景](./ADR-026-Sprite-Sort-Exact-Order.md)）。ADR-026 落地后图层只需普通 order。
6. **消费面**：`Scene::Tilemap()` 调用点分布在 18 个文件（测试 33 处最多）；三个只读 native（`ScriptHost.h:213-215`）；仓内调用方只有 `TestScript.cs` 与 `combat-test/CombatDirector.cs`。外部工程《妖潮渡劫》将重做，不作兼容约束（用户 2026-11-27）。
7. **性能**：tilemap spike（E5 之前测）256×256 满图每层 scene 段 +3.3ms；归因（准备段遍历全部瓦实例）未经仪器确认，且 E5 之后未重测。

## 决策（D1–D13，2026-11-27 拍板）

### D1 数据形状：`TilemapData` 原位演进为 `layers[]`

- `Scene::Tilemap()` 接口不变；`TilemapData` 持 `w/h/cell` 与 `layers`，每层自带 tileset、order、碰撞开关、启用开关与 `tiles`。
- 派生缓存分两层：每层一份（sprite / solid / group / autotile 快照、chunk 代数），整图一份合并 `walkable` 与 `nav`。
- 备选（不取）：图层即对象（每层一个实体 + 组件）——层级、Inspector、序列化全免费，但图层会进 Play 态实体流与 StateHash 组件面，且与「瓦片地图是场景级数据」（ADR-021 D3）冲突。

### D2 图层身份 = 稳定 layerId（设计稿 R7）

- 每层入档 `id`（u32，从 1 起，只增不复用）；名字唯一但可改。脚本、Undo 差分、层级行 ImGui ID 都用 layerId。
- C# 按名解析一次后自缓存（`animEventIdByName` 先例）。删除、复制、拖序都不影响已缓存的引用。
- 备选（不取）：数组下标 + 规则（删除后前移、复制恒追加）——脚本缓存的下标会静默指到别的层。

### D3 叠放：图层带普通 order，「实体」分隔线是编辑器约定（设计稿原 R2 作废）

- 图层是普通渲染实例，走 [ADR-026 D1](./ADR-026-Sprite-Sort-Exact-Order.md) 的规则；没有排序带，没有层数上限（每侧受 int16 限制，实际用不满）。
- 列表序 = 叠放序（上 = 盖在上面）。编辑器按列表序维护 order 并落盘：线下层自 −32768 起向上每层 +1，线上层自 32767 起向下每层 −1。实体的 order 落在两段之间（默认 0；按 Y 排序时 = 世界 Y），所以线下必垫底、线上必盖顶。
- 前提：按 Y 排序的实体 order = 世界 Y，「线上必盖顶」要求地图高度（格数 × 格边长）小于 32767px。地图上限是 1024 格 × 256px，超过这个高度时线上段与实体会失准——触发登记（order 缩放系数，或加宽 order）。
- Ground 保持 −32768，旧档迁移后画面不变。新建 / 复制的层落在紧贴实体的一端，其他层的 order 不变。
- order 在检查器里只读；换段用「位置」下拉或层级拖拽。
- 图层固定在 sortingLayer 0。要放到更高排序图层时再立项（触发登记）。

### D4 「未画」哨兵 `kNoTile = UINT32_MAX`（设计稿 R6）

- 擦除 = 写入哨兵，恒可用；新建地图整图哨兵；未画格不建渲染实例；哨兵格可走；自动瓦邻居把哨兵当断开。
- tileset 的 `empty` 键降为遗留：照读不报错，但不再有任何行为；「设为空瓦 / 清除空瓦」入口移除。
- 旧档里已画的空瓦保持为普通瓦，不做归一（对 td-autotile 归一等于删掉所有墙）。
- 备选（不取）：兼容沿用——定义了空瓦的 tileset 擦除和新图仍用它。TD「新图全是墙、擦除即补墙」的流程不变，但保留「擦除会画墙」和两种「空」。**已知影响**：td-autotile 的作者流程变为「先洪水填墙，再刻路面」。

### D5 碰撞合并

- 一格可走 = 所有「参与碰撞 ∧ 启用 ∧ 已解析」的层在该格都非 solid 且非哨兵。
- 流场重建只在合并后的碰撞面变化时触发；改非碰撞层、拖序、重命名不触发。

### D6 单层降级（设计稿 R8）

- 某层 tileset 查无、不可读或解析失败：只降级该层——不渲染、不参与碰撞，红字带层名；其余层照常。
- 瓦号越域同样降为该层拒载（原整图拒载）。
- 缺 tileset 的碰撞层按「全可走」处理，与现网整图失败、Unity 一致。备选（不取）：全阻挡——墙不会消失，但角色可能被卡住。
- 没有任何已解析的碰撞层时钳制旁路，口径同现网「未解析」。

### D7 StateHash

- 入哈希面 = `w, h, cell, layerCount`，然后按数组序每层 `collision, enabled, tilesetGuid, tiles` 原始字节。
- 图层名、order、id、锁不入哈希。无 tilemap 仍是空态零字节。

### D8 场景档 v3 与迁移

- `kSchemaVersion` 2 → 3。v2 的单层段包成一层 `{id:1, name:"Ground", order:-32768, collision:true, enabled:true}`，`tiles` 原样搬。
- `Migrate` 的 `case 1` 把版本戳写成 `kSchemaVersion` 而不是 `fromVersion + 1`（`SceneArchive.cpp:688`），升到 3 之前改成逐级；补 v1 → v3 直通单测。
- `tools/packager/main.cpp:638-640` 与 `Editor/Templates/TdTemplateGen.cpp:501-503` 的硬编码段同步。

### D9 SDK 面

- `Tilemap.IsWalkable(x, y)` 不变（合并语义）。`Tilemap.TryGetInfo` 增出参 `layerCount`。
- `Tilemap.GetTile(x, y, layerId)`：未画 / 越界 / 无此层 = −1。保留两参 `GetTile(x, y)`，映射到数组首层。
- 新增 `Tilemap.LayerId(name)`（找不到 = 0）。native vtable 61 → 62（拆表线 72，余量 10）。

### D10 编辑器交互（设计稿 U1–U20 与 R1 / R3 / R4 / R5）

- **选择**：选中图层 = 活动图层 = 笔刷目标；图层选中态与实体选中互斥，不抢右栏标签。
- **层级**：树顶「瓦片地图」合成组，仅场景有瓦片地图时出现（R4）；每层一行（名称、眼睛、锁、「活动」徽标）；单击选中，F2 / 双击重命名，Ctrl+D 复制，Del 删除；拖序即改 order，跨分隔线即换段；新建 / 复制的层紧贴实体落点；非空层删除、清空弹确认并报格数；搜索态不显示组。
- **Play 态**：拖序、重命名、删除禁用；眼睛与锁定可切，随 Stop 丢弃。Play 中切眼睛是调试性全效（渲染 + 碰撞），不落盘、不进金档。
- **眼睛 = 持久化「启用」**，运行时不渲染、不碰撞（R1）。**锁 = 会话态**，不落盘，禁笔刷，不禁选中 / 重命名 / 排序。
- **瓦片面板**：顶部图层条（下拉切活动层 + 眼睛 / 锁）；工具只作用于活动层，锁定 / 停用时绘制类工具禁用并黄字；取色自顶层向下命中第一个非空格、跳过停用层，并切到命中层（R3）；瓦片格随活动层的 tileset；新建表单不变，首层命名 Ground。
- **检查器图层页**：名称、只读信息行、字段表（位置 / 上移下移 / tileset / 参与碰撞 / 启用 / 锁定）、统计、清空 / 删除。改 tileset 时越界的格回落为「未画」并在 Console 报数（R5）。tileset 缺失时红字带层名并说明只降级该层。
- **图层不是实体**：不挂脚本、变换、组件，不进 Play 态实体流。

### D11 Undo

- 图层操作（新建 / 删除 / 重命名 / 排序 / 开关）走结构轨；绘制仍是格差分，记录 layerId；字段改动走属性轨。

### D12 性能

- 未画格不建渲染实例（随 D4 落地）。
- 视口外 chunk 是否跳过准备段：先在 E5 之后重测多层成本，再决定做不做。
- 门禁：bench-combat-50k 不回退；单测断言「未画格零渲染实例」。
- **落地追记（M12 批④，2026-11-28）**：多层成本已重测（[DevLog](../DevLog/2026-11-28-m12-b4-multilayer-render-collision.md) §4/§5）——96²×3 稳态准备 0.83ms（视口剔除后 0.53ms）、128²×3 1.93ms（1.35ms）、256²×3 9.87ms（5.55ms）；首铺帧数随层数线性（4 chunk/帧：96²×3 27 帧、128²×3 48 帧）。**决定：本段不做视口外 chunk 跳过**——目标规模省时 <1ms，不够抵消相机移动时 chunk 创建/销毁的抖动与 popping。触发条件：实际关卡已烘瓦数 > 64k 或 tilemap 准备段 > 2ms/帧；届时第一杠杆 = 预算随层数放大（4×层数，上限 16），仍不够再做视口流式。**订正（2026-11-28 追认时，[追认 §3](../DevLog/2026-11-28-m12-b1-b4-ratify.md)）**：两个触发条件分别对应不同杠杆——预算放大只缩短首铺帧数、不降稳态每帧成本。① 已烘瓦数 > 64k（首铺慢）→ 预算随层数放大（4×层数，上限 16）；② 准备段 > 2ms/帧（稳态贵）→ 视口外 chunk 跳过准备段（同批实测可省：128²×3 0.58ms、256²×3 4.32ms），仍不够再做视口流式。128²×3 稳态 1.93ms 已贴近条件 ②，实际关卡大于此规模时在 M12 批⑥ 性能终测用真实地图量一次。

### D13 不做清单

- 图层实体化；逐格碰撞覆写；运行时改图 API（沿用 ADR-021 Non-goals）。
- 图层选 sortingLayer；图层与精灵按 Y 混排（瓦片作为 Y 排序对象，Godot / Unity 可做）——触发登记。
- 命名排序图层（归 ADR-026 触发登记）。

## 形状（冻结；变更走修订注记）

### S1 运行时结构（字段名实现批可微调）

```cpp
struct TilemapLayer {
    uint32_t id;              // 稳定身份（D2）
    std::string name;
    uint64_t tilesetGuid;
    int16_t order;            // 普通排序值（D3）
    bool collision, enabled;
    std::vector<uint32_t> tiles;   // w×h；UINT32_MAX = 未画（D4）
    // 派生：resolved / resolveEpoch / tileSpriteIds / tileSolid / tileGroups /
    //       autotile 快照 / chunkEpoch
};
struct TilemapData {
    uint32_t w, h, cell;
    std::vector<TilemapLayer> layers;   // 数组序 = 层级列表序（自上而下）
    uint32_t nextLayerId = 1;
    std::vector<uint8_t> walkable;      // 合并（D5）
    NavField nav;
};
```

### S2 场景 tilemap 段（schemaVersion 3）

```json
"tilemap": { "w": 40, "h": 24, "cell": 32,
  "layers": [ { "id": 1, "name": "Ground", "tileset": "<guid hex>", "order": -32768,
                "collision": true, "enabled": true, "tiles": "<RLE>" } ] }
```

- `layers` 为空等价于无 tilemap。RLE 字母表不变；解码校验长度 = w×h，值域 = 哨兵或 `< tiles 数`。
- `name` 非空且唯一；`id` 非 0 且互异；`order` 落在 int16。

### S3 哨兵规则

- 解析期二级校验、`walkable` 派生、自动瓦邻居连通判定、已画格数统计都以「值 ≠ UINT32_MAX」为已画判据。

### S4 SDK 签名

- `tilemapInfo(int32_t* w, int32_t* h, int32_t* cell, int32_t* layerCount)`
- `tilemapGetTile(int32_t x, int32_t y, uint32_t layerId)`
- `tilemapIsWalkable(int32_t x, int32_t y)`（不变）
- `tilemapLayerId(const char* name)`（新槽）

## 设计稿裁决落点

| 设计稿编号 | 裁决 | 落点 |
|---|---|---|
| R1 眼睛语义 | 持久化「启用」，运行时生效 | D10 |
| R2 排序带 | 作废（规则改为精确排序） | ADR-026 D1 / 本文 D3 |
| R3 取色 | 跨层命中并切到命中层 | D10 |
| R4 无图空态 | 不显示图层组 | D10 |
| R5 改 tileset 越界 | 回落为未画并报 Console | D10 |
| R6 空瓦与擦除 | 恒用哨兵 | D4 |
| R7 图层身份 | 稳定 layerId | D2 |
| R8 碰撞层缺失 | 全可走 | D6 |
| R9 按 Y 排序默认 | 默认不勾 | ADR-026 D3 |

## 后果

- 正向：一张图可以有多套 tileset；碰撞层与装饰层分离；作者能停用、锁定、单独排布图层；擦除在所有 tileset 上可用；未画格不再付渲染成本；单层故障不再拖垮整图。
- 代价 / 风险：场景档升版（迁移链 + 两处硬编码）；三个 native 改签名（仓内两处调用方随批更新）；td-autotile 的作者流程改变（D4）；编辑器选择模型新增「图层选中」态，是本段最大交互面；多层后瓦实例总数上升，性能以重测为准。
- 未做：图层 sortingLayer；图层按 Y 混排；逐格碰撞覆写；运行时改图。

## 参考

- 前置：[ADR-026](./ADR-026-Sprite-Sort-Exact-Order.md) · [排序 spike 报告](../Reports/2026-11-27-sort-exact-spike.md)
- 被推翻 / 修订：[ADR-021](./ADR-021-Tilemap-Data-Rendering-Navigation.md) D1 排序句、D5、D6 擦除落点、S1–S4
- 设计稿：[总览](../TilemapLayers/prototype-overview.svg) · [层级](../TilemapLayers/prototype-hierarchy.svg) · [瓦片面板](../TilemapLayers/prototype-tile-palette.svg) · [检查器](../TilemapLayers/prototype-inspector-layer.svg) · [生成器](../TilemapLayers/build-prototypes.mjs)
- 现行实现：`Engine/ECS/Tilemap.h` · `Engine/Assets/PlayCaches.cpp`（`ResolveTilemap`）· `Engine/Serialization/SceneArchive.cpp` · `Engine/Renderer/SceneExtractor.cpp` · `Editor/Interaction/TileBrush.cpp` · `Editor/Panels/TilePalettePanel.cpp` · `tests/engine/TilemapTests.cpp`

### 2026-11-28 修订注记（[ADR-029](./ADR-029-Dual-Grid-Terrain-Layers-And-Sheet-Tilesets.md) 双网格地形层 + 整图瓦片集，用户拍板 D1–D5「按推荐」）

- **`layers[]` 增补「地形层」种类**：每格存地形 id，显示瓦按双网格派生、不入档；用增量键、场景 schema 维持 3，旧档逐位零漂移（ADR-029 D2/D3）。
- **D12 / D13 口径不变**：ADR-029 D6 沿用 D12 的 chunk 预算与触发口径；Non-goals 沿用 D13（运行时改图的**阻挡部分**由 ADR-029 D11 放开（2026-11-29），其余——运行时写地形 / 瓦片、按 Y 混排、sortingLayer 等——仍不做）。
