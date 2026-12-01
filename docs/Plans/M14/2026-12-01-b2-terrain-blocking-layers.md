# M14 批② —— 引擎数据面：地形层（②a）+ 阻挡层（②b）

Status: **✅ 机器面 2026-12-02**（2026-12-01 开工；[收口 DevLog](../../DevLog/2026-12-02-m14-b2-terrain-blocking-layers.md)：单测 **37,202（+155）** / script-tests 2,159 / `--smoke-tilemap` 13 → 17 项 / vtable 62 → 64 / **l2 rc=0**（回归 full 54/54 · bench 全过 · 金回放四档 4/4）/ bench-tilemap-layers 与 bench-combat-50k 同会话 A/B 零回退；≈ 2.5k 改动行（超 2k 上限，超出全在测试与夹具）；已拷回主树；**已提交 `d584554` / `8503805` / `7ce7ebc`（代码三笔，2026-12-02 用户「提交吧」）+ docs 随后一笔**。开工记录：用户开工令「批②开工，你负责分配和审核，执行：deepseek-implementer」；开工 check-in 三问未获答复 → §5 裁决点按主会话推荐先行（M13 批② / M15 批⑯ 先例）→ **D-②-1..12 已追认 2026-12-02（零翻案，[追认 DevLog](../../DevLog/2026-12-02-m14-b2-ratify.md)）**）。执行 = **独立 worktree `build/worktrees/m14-b2`**（detached @ `8e7b21f` = main HEAD；主树在途 M9 S8 未提交改动不混入，批① 先例）+ 主会话两段任务书（TB-②a → TB-②b，串行）+ `deepseek-implementer`，主会话逐行审核；提交单元 (a)–(d) 见 §8。范围与判据 = [M14.md §2 批②](./M14.md)；设计基准 = [ADR-029](../../ADR/ADR-029-Dual-Grid-Terrain-Layers-And-Sheet-Tilesets.md) D1–D6 / D10 / D11 + [双网格 spike §2](../../Reports/2026-11-28-dual-grid-spike.md) 第 2–5 条（派生规则原样落地）。

## 1. 目标与范围

**目标**：场景 tilemap 多出两种真值——**地形层**（每格地形 id，显示瓦由纯函数派生，渲染半格偏移）与**阻挡层**（每格来源位，合成进 walkable，运行时可成批写）——为批③「画地形不画瓦」与「阻挡笔刷」提供数据与运行时地基。本批**不含任何编辑器笔刷 / 面板 UI**。

**范围内**

1. ②a 地形层：`layers[]` 新增层种类 `terrain`（每格地形 id 入档、入 StateHash）；`ResolveTilemap` 逐层地形定义快照 + 显示瓦派生（16 例 / 等级栈 / 增量闭包 4 格 / 边界一圈）；`SceneExtractor` 显示子层 chunk 烘焙 + 半格偏移；SDK 地形查询槽（vtable 62 → 63）；`.tileset` 地形等级唯一性校验。
2. ②b 阻挡层：tilemap 段逐格来源位（手绘 / prefab 脚占地 / 运行时脚本 / 地形定义）；`RebuildMergedWalkable` / `RecomputeWalkableAt` 合成式；运行时成批写接口 + SDK 槽（63 → 64）；StateHash；金回放第 4 档 `tilemap`。
3. 测试：单测 + script-tests + `--smoke-tilemap` 扩 + 金回放新档 + bench 不回退。

**不做**：地形笔 / 阻挡笔刷 / 叠加显示 / 地形面板（批③）；prefab 脚占地写入（批③b——本批只预留 bit1，不写入）；工具公约数（批④）；图章 / 随机笔刷（批⑤）；Manual 15 重写（批⑥）；运行时写地形 / 瓦片、分块加载（ADR-029 Non-goals）；chunk 预算调整（ADR-027 D12 触发口径）；47 类自动瓦任何改动（冻结）。

## 2. 现状核对（2026-12-01 主会话 + 三路只读侦察；HEAD `8e7b21f`）

| # | 事实 | 佐证 | 处置 |
|---|---|---|---|
| 1 | **`TilemapData` 是 Scene 级 `unique_ptr` 状态，不是 ECS 组件**——无 `REGISTER_*` / 无 `hashWhenEmpty`；哈希贡献 = `ComputeStateHash` 手写尾段 | `Engine/ECS/Scene.h:121-128` / `:160-161`、`Scene.cpp:19-26`、`ComponentCatalog.cpp:541-596`（无 tilemap 条目） | 哈希改动落 T6 / T15 |
| 2 | `TilemapLayer` 入档字段 = id / name / tilesetGuid / order / collision / enabled / tiles；派生 = resolved / tileSpriteIds / tileSolid / tileGroups / autotile 四项 / chunkEpoch；`TilemapData` 合并派生 = walkable / collisionActive / collisionEpoch / resolveEpoch / chunksX·Y / nav | `Engine/ECS/Tilemap.h:52-76` / `:78-89` | T1 加 kind + terrains + 地形派生 |
| 3 | 合并碰撞只有两个入口：`RebuildMergedWalkable()`（整图 AND，`active` = 任一参与层，真变才 bump）与 `RecomputeWalkableAt(x,y)`（单格，翻转才 bump）；`ParticipatesInCollision()` = collision ∧ enabled ∧ resolved；两函数只读 `tiles` + `tileSolid` | `Tilemap.h:133-154` / `:158-178` / `:75` | 阻挡必须显式接进两条路径（T13） |
| 4 | `ResolveTilemap` 逐层重置派生 → 值域校验 → sprite / solid / group / autotile 快照 → `chunkEpoch.assign(resolveEpoch)` → `RebuildMergedWalkable()`；**不缓存 `ts.terrains`**；入口 `LEMON_ASSERT(layer.tiles.size() == n)` | `Engine/Assets/PlayCaches.cpp:268-378`（断言 `:286`，快照 `:331-366`，合并 `:371`） | T4 地形分支 + 断言按 kind |
| 5 | 场景档 schemaVersion 3；写 `:386-405` 从零重建 JSON（未知键写回丢弃）；`ParseTilemapSeg :500-628` 只 `contains()` 已知键（未知键读时忽略）——**ADR-029「待核实」项答案：忽略 + 丢弃**；`layers[i].tiles` 必填 | `Engine/Serialization/SceneArchive.h:33` / `.cpp:386-405` / `:500-628`；`TilemapCodec.h:17-27`（仅 u32 RLE） | T5 / T14 增量键 |
| 6 | StateHash tilemap 尾段 = w/h/cell/layerCount + 逐层 collision(1B) / enabled(1B) / tilesetGuid(U64) / tiles 原始字节；无图 = 零字节 | `Engine/ECS/StateHash.cpp:89-102` | 地形 / 阻挡各自「缺省零字节」 |
| 7 | 渲染 chunk 通道内联在 `SceneExtractor::Extract`：逐层 `tileChunksByLayer_`，绑定 = tm 指针 + `TilemapGen` + 层数；重烘判据 = `c.epoch != chunkEpoch[ci] ‖ c.order != layer.order`；预算 `kChunkRebuildBudget = 4` **全层共享**；位置 = `CellCenter` + `SetAll` | `Engine/Renderer/SceneExtractor.h:64-73`、`.cpp:18-19` / `:110-202`（绑定 `:122-131`，usable `:141-149`，重烘判据 `:158-160`，位置 `:185-191`） | T7 改「chunk 平面」 |
| 8 | **`RenderableManager::Create` 取 `free_.back()`——LIFO 空闲表**；重烘先毁后建 → 同 order 的池序每次重烘都可能翻乱 | `Engine/Renderer/Renderable.cpp:38-40` / `Renderable.h:184` | 子层必须占独立 order（D-②-5） |
| 9 | `CellCenter` 同时是 SDK `Tilemap.CellToWorld` 口径（`TestScript.cs:1622` 钉 `(80,16)`）与编辑器 hover / 流场箭头锚点 | `Tilemap.h:215-218`、`Tilemap.cs:67-77`、`ViewportPanels.cpp:495-505` / `:1147` | **不动 `CellCenter`**，新增 `DisplayCellCenter`（D-②-12） |
| 10 | `TestTilemapChunkRender` 钉预算 4/2/0 与 `posX==16`（cell 32）；`TestTilemapLayerRender` 钉逐层 order / enabled / resolved / 哨兵 | `tests/engine/RendererTests.cpp:1681-1790`（`:1731-1736`、`:1751-1754`）/ `:1794-1848`，注册 `:1882-1883` | 零改且必须保持绿 |
| 11 | NavSignature 只混 `collisionEpoch`；NavigationSystem 签名变 ∧ 距上次重建 ≥15 tick 才重建；Movement 读 `collisionActive` + `WalkableWorld` | `Engine/ECS/NavField.cpp:88-117`、`Engine/Systems/Systems.cpp:835-840` / `:1095-1096` / `:1115-1119` | 阻挡写 → epoch 真变 → 门控天然沿用 |
| 12 | vtable `NativeApiVtable` = `ScriptHost.h:62-220`，尾四槽 tilemapInfo / GetTile / IsWalkable / LayerId；**无槽数常量、无 `static_assert`**（62 只在注释与文档）；拆表线 72 只在 ADR-018；错位只靠逐槽端到端测试抓 | `ScriptHost.h:209-219`、`ScriptHost.cpp:731-734`、`NativeApi.cs:90-93` / `:134-144`、`ADR-018:14-17` | 加槽 + 机器钉（D-②-10） |
| 13 | 三处镜像：`ScriptHost.h` 槽位 + `kNativeApi` 聚合初始化 + `NativeApi.cs` 字段序（漏一 = C# 读位错乱）；SDK / Entry / TestScript 同目标 `lemon-dotnet-asm` | `ScriptHost.cpp:673-734`、`NativeApi.cs:14-94`、`Engine/Scripting/CMakeLists.txt:41-49` | T8 / T16 三处同批 |
| 14 | script-tests：无属性 / 无表，`main()` 顺序调用；`TestTilemapChannel` 夹具手种 `TilemapData`（4×4，Ground id 1 碰撞 + Deco id 2），探针 `TilemapProbeBehaviour`（typeId 34）帧 1 发 Custom **1261**；行为数钉 38（`main.cpp:350` / `:2821-2830`）；YSort 占 1262 | `tests/script/main.cpp:3260-3349` / `:3879`、`TestScript.cs:1606-1636` | 扩既有探针（不加行为、不动计数） |
| 15 | `--smoke-tilemap`：夹具手写 `Map.scene` v3（40×24 cell 32，Ground/Decor/Top 三层 + 标记 + NavGoal + FlowFollower），13 个布尔 AND，帧脚本 f60 采编辑 / f70 Play / f78 采 Play / f150 裁决；回归步 `--frames 240 --validate` | `Editor/App/EditorAppSmokeTilemap.cpp:42-49` / `:93-227` / `:258-346` / `:406-423`、`EditorApp.h:873-895`、`tools/editor-regression.sh:669-671` | T12 / T18 扩 |
| 16 | 瓦片笔刷闸 `TilemapPaintReady` 要求 `layer.tiles.size() == n`；`ClearLayer` 走 `CountPainted` | `Editor/Interaction/TileBrush.cpp:21-27`、`Editor/Layers/TilemapLayerOps.cpp:201-213` | 地形层笔刷天然 no-op（单测钉）；ClearLayer 按 kind（T9） |
| 17 | 金回放三档（sim-st / sim-mt / script）全走 `bench-sim` / `bench-script`，**零 tilemap 场景**；录制器内联在 `bench-sim/main.cpp`（`LREPLAY1` 头 + 逐帧 `h <frame> <hash>`），无共享助手；`bench-td-flow` 202 行、夹具**手种** `walkable` / `tileSolid` / `collisionEpoch`，无 `--replay` | `tools/replay-golden.sh:17-24` / `:31-39`、`Samples/bench-sim/main.cpp:146-176` / `:244-249`、`Samples/bench-td-flow/main.cpp:45-75` | 新档 = 新档位（D-②-9，T19） |
| 18 | gate：`Engine/ECS/*` → sim（带 sim-st sim-mt script 回放）；`Engine/Serialization/*` → serial；`Engine/Renderer/*` → renderer；`Engine/Scripting/*` → script；`EditorAppSmokeTilemap.cpp` → ed-tilemap；`tests/*` → unit；新文件 `ECS/TerrainDerive.*` 自动归 sim | `tools/gate.sh:193-213` / `:249-251`、`AREA_TABLE :117-169`、强制回放 `:340` | T19 为 sim / serial / full / gold 行加 `tilemap` 档 |
| 19 | `.tileset` 地形定义解析：id ≥ 1 唯一、tiles 恰 16、值域 < tiles[]；**level 无唯一性约束** | `Engine/Assets/TilesetAsset.cpp:117-148`、`TilesetAsset.h:41-47` | T3 增「level 集内唯一」（D-②-4） |
| 20 | 单测框架：`Expect(cond, what)` 计 `g_checks`，`kChecksFloor = 36300`（`TestMain.cpp:34`）；注册 = `Run<Domain>Tests()` 内顺序调用 | `tests/engine/TestFramework.h:11-17`、`TilemapTests.cpp:2486-2530` | T10 / T17 |

## 3. 设计定形（落地口径；取舍见 §5）

### 3.1 地形层数据形状（T1）

```cpp
enum class TilemapLayerKind : uint8_t { Tiles = 0, Terrain = 1 };
struct TerrainDefSnapshot { uint32_t id, level; bool blocking; uint32_t tiles[16]; }; // 解析期快照，(level 升序, id 升序)
struct TerrainDisplayLevel { uint32_t level, defIndex;            // 下标 = 子层序 k（自底向上）
                             std::vector<uint32_t> displayTiles;  // (w+1)×(h+1) 行主序；kNoTile = 无实例
                             std::vector<uint32_t> chunkEpoch; }; // 显示 chunk 代数
struct TilemapLayer {
    // …既有字段不动…
    TilemapLayerKind kind = TilemapLayerKind::Tiles;  // 入档：地形层写 "kind":"terrain"，普通层不写
    std::vector<uint32_t> terrains;                   // 入档（地形层）：w×h 地形 id，0 = 未设置；普通层恒空
    std::vector<TerrainDefSnapshot> terrainDefs;      // 派生
    std::vector<TerrainDisplayLevel> displayLevels;   // 派生
};
```

- 不变量：`kind == Tiles ⇒ terrains.empty()`；`kind == Terrain ⇒ tiles.empty()`（解析期强制；既有「`tiles.size()==n` 才可用」闸门全部自动把地形层当「无瓦数据」处理，含碰撞合并 / 笔刷 / 提取器 / `TileAt`）。
- `TilemapData` 新增：`DisplayCellCenter(vx, vy) = (vx·cell, vy·cell)`（D6 半格偏移 = `CellCenter − cell/2`，烘焙期专用）、`FirstTerrainLayer()`、`TerrainPlaneCount()`（Σ 已解析地形层的 `displayLevels.size()`）、`DisplayChunkCounts(layer, cx, cy) = ceil((w+1)/16) × ceil((h+1)/16)`。

### 3.2 派生纯函数（T2，`Engine/ECS/TerrainDerive.{h,cpp}` 新文件；ADR-029 D1/D2/D4，spike §2 第 2–5 条原样）

- 显示格 `v=(vx,vy)`，`vx∈[0,W]`、`vy∈[0,H]`；四角 `c0=(vx−1,vy−1)` 左上、`c1=(vx,vy−1)` 右上、`c2=(vx−1,vy)` 左下、`c3=(vx,vy)` 右下。
- `levelOf(c) = 图外 ‖ terrains[c]==0 ? NONE : terrainDefs[id].level`（NONE 低于任何等级）。
- 子层 k 对应 `terrainDefs[k]`（等级 `L_k`）：`code_k = Σ_i [levelOf(c_i) ≥ L_k] << i`；`displayTiles_k[v] = code_k == 0 ? kNoTile : terrainDefs[k].tiles[code_k]`。整数运算、数组序遍历、无环境依赖。
- 接口：
  - `void DeriveTerrainDisplay(const TilemapData&, TilemapLayer&)`——全量重建各级 `displayTiles`（分配 / 重分配到 `(w+1)×(h+1)`），不动 `chunkEpoch`（调用方 `assign(resolveEpoch)`）。
  - `TerrainDeriveUpdate{changedTiles, bumpedChunks} DeriveTerrainDisplayAt(TilemapData&, TilemapLayer&, int32_t x, int32_t y)`——增量（D1 闭包）：只重算 `v ∈ {(x,y),(x+1,y),(x,y+1),(x+1,y+1)}`，触及显示 chunk 的 `chunkEpoch[ci] = ++tm.resolveEpoch`（去重）；返回计数供批③ Undo / 诊断。形状对齐 `TilemapAutotile.h:15-35` 的 `AutotileUpdate`。
  - `uint32_t TerrainCornerCode(const TilemapData&, const TilemapLayer&, int32_t vx, int32_t vy, uint32_t subLayer)`——测试 / 探针用。
- 查表口径：地形 id → 定义用**按 id 排序的下标表 + 二分**（定义数不设上限）；全量派生先把每格 `level` 预算成临时 `cellLevel` 数组（图外 / 未设 = −1），增量只算 4 格；禁止哈希表（遍历序确定性）。
- 显示 chunk：`dChunksX = ceil((W+1)/16)`、`dChunksY = ceil((H+1)/16)`，下标 `ci = vy/16·dChunksX + vx/16`。

### 3.3 渲染：chunk 平面 + 半格偏移（T7）

- `SceneExtractor` 把 `tileChunksByLayer_`（逐层）推广为 **chunk 平面列表** `tilePlanes_`：`TilePlane{uint32_t layer; int32_t sub; /* −1 = 普通层 */ uint32_t chunksX, chunksY; int16_t order; std::vector<TileChunk> chunks;}`。每帧先按 `tm` 重算平面描述（层序 → 子层序升序），与已绑定列表任一项不同（含数量）→ 整体销毁重建（沿用 `:122-131` 的销毁路径）。
- 普通层：一个平面，`order = layer.order`，瓦源 `layer.tiles`，尺寸 `tm->chunksX/Y`，位置 `CellCenter`——**逐字不变**。
- 地形层：每个 `displayLevels[k]` 一个平面，`order = clamp(layer.order + k, −32768, 32767)`（D-②-5：LIFO 空闲表下同级靠池序不可靠），瓦源 `displayTiles`（`kNoTile` 不建实例），尺寸 `dChunksX/Y`，位置 `DisplayCellCenter`；`usable = enabled ∧ resolved ∧ displayLevels.size() > k ∧ displayTiles.size()==(w+1)(h+1) ∧ chunkEpoch.size()==dChunkCount`。
- 预算 `kChunkRebuildBudget = 4` 不动，全平面共享；遍历序 = 层数组序 → 子层序升序（确定性）。

### 3.4 存档与 StateHash（T5 / T6 / T14 / T15）

```json
{"tilemap":{"w":40,"h":24,"cell":32,
  "layers":[{"id":1,"name":"Ground","tileset":"…","order":-32768,"collision":true,"enabled":true,"tiles":"…"},
            {"id":4,"name":"Terrain","kind":"terrain","tileset":"…","order":20,"collision":false,"enabled":true,"terrains":"…"}],
  "blocked":"…"}}
```

- `kind` 缺省 / `"tiles"` = 普通层；`"terrain"` = 地形层（须有 `terrains`、**不得有 `tiles`**）；其他值拒载 `scene tilemap: layers[%zu] kind invalid`。普通层**不得有 `terrains`**。`terrains` 走既有 u32 RLE（`Decode(…, w×h, UINT32_MAX)`），地形 id 值域在解析期按层降级。schemaVersion 维持 3（ADR-029 D3）。
- 写：地形层写 `kind` + `terrains`，不写 `tiles`；普通层键集逐字不变。
- StateHash：逐层 tiles 字节之后，地形层追加 `tag=1`(1B) + `U64(terrains.size())` + 原始字节；普通层零新增字节。阻挡：层数组之后，`blocked` 非空时追加 `tag=2`(1B) + `U64(size)` + 原始字节；空 = 零字节。「地形定义引用」= 既有 `tilesetGuid` + 格内 id（D-②-7）。
- `blocked`（②b）键 `"blocked"` = tilemap 级，RLE 值 0/1 经 u32 窄化包装（编码 `(blocked[i] & kBlockHand) ? 1 : 0`，解码 `maxVal = 1`）；无手绘位不写键；解码全零 → 保持空。

### 3.5 解析期（T4，`ResolveTilemap`）

- 入口断言按 kind：普通层 `tiles.size()==n`，地形层 `terrains.size()==n`。tileset 查找 / 解析 / `tileSpriteIds` 快照两 kind 共用；`tileSolid` / `tileGroups` / autotile / `emptyTile` / `chunkEpoch` 仅普通层。
- 地形分支：`terrainDefs` = `ts.terrains` 按 `(level 升序, id 升序)` 快照；逐格校验 `id != 0 ⇒ id ∈ defs`，否则 `++st.outOfDomain` + WARN「地形 id %u 越地形定义域」+ 该层拒载（`continue`，与瓦片越域同款）；`DeriveTerrainDisplay` 全量；各级 `chunkEpoch.assign(dChunkCount, tm->resolveEpoch)`；`resolved = true`。

### 3.6 SDK 地形查询槽（T8，vtable 62 → 63）

```cpp
int32_t (*tilemapGetTerrain)(int32_t x, int32_t y, uint32_t layerId); // 地形 id（≥1）；0 = 未设置/无图/未解析/越界/无地形层；layerId 0 = 首个地形层
```

- C#：`Tilemap.GetTerrain(int x, int y)` / `GetTerrain(int x, int y, int layerId)`；`Tilemap.cs` 头注「运行时改图 API 不做」改为「运行时写地形 / 瓦片不做；阻挡写见批②b」。
- 机器钉（D-②-10）：`ScriptHost.h` 结构体之后 `static_assert(sizeof(NativeApiVtable) == 63 * sizeof(void*))`（②b 后 64）；`NativeApi.cs` `HandshakeSelfTest` 增 `sizeof(NativeApi) == 63 * sizeof(void*)` 检查（②b 后 64）——script-tests `TestApiHandshake` 兜底。

### 3.7 阻挡层：来源位（T13，D-②-2 推荐）

```cpp
constexpr uint8_t kBlockHand = 1, kBlockPrefab = 2, kBlockRuntime = 4, kBlockTerrain = 8;
struct TilemapData { … std::vector<uint8_t> blocked; /* w×h；空 ⇔ 无任何阻挡（存档缺省不写、哈希零字节）*/ … };
/// 运行时成批写（SDK 槽 / bench 直调）：cells = 行主序格下标，set = 置 / 清 kBlockRuntime。
/// 同步落地；返回 walkable 真变格数；任一格真变 → collisionEpoch 恰 +1；写后无位 → blocked 释放。
uint32_t SetBlockedRuntime(const uint32_t* cells, uint32_t count, bool set);
```

- 合成式（D11 留批②，D-②-3）：**叠加式**——`walkable[i] = !(任一参与层 solid) ∧ blocked[i]==0`；阻挡只能加、不能解 solid。`collisionActive` = 任一参与层 **或** `blocked` 非空。
- 两条合并路径都先算地形位：`blocked[i] = (blocked[i] & ~kBlockTerrain) | (参与碰撞地形层该格地形 `blocking` ? kBlockTerrain : 0)`，再合成；`RebuildMergedWalkable` 整图、`RecomputeWalkableAt` 单格；写后全零 → `blocked` 释放（保持「空 ⇔ 无阻挡」）。
- bit1 `kBlockPrefab` 本批只预留常量与文档，无写入方（批③b 接入）。

### 3.8 SDK 成批写槽（T16，vtable 63 → 64）

```cpp
int32_t (*tilemapSetBlocked)(const int32_t* cells, int32_t count, int32_t set); // 返回 walkable 真变格数；空宿主/无图/未合并 = 0；越界下标逐个跳过
```

- C#：`Tilemap.SetBlocked(ReadOnlySpan<int> cells, bool blocked) → int`（`fixed` 钉住）、`SetBlocked(int x, int y, bool) → int`、`SetBlockedRect(int x, int y, int w, int h, bool) → int`。同步落地（写后同帧 `IsWalkable` 即见新值；系统注册序固定 = 确定性等价于帧末落地，D-②-8）。

### 3.9 金回放第 4 档 `tilemap`（T19，D-②-9 推荐）

- `bench-td-flow` 加 `--record F` / `--replay F`：`LREPLAY1` 头 + `seed %llu threads %d`；测量循环每帧 `world.Step` 后记 `h <frame> <StateHash 十六进制>`（预热不记）；回放逐行比对，RESULT 行带 `replay=%s mismatches=%llu`。移植自 `bench-sim/main.cpp:146-176` / `:244-249`。
- 夹具改造：墙 / 柱改为 `blocked[i] = kBlockHand` + `RebuildMergedWalkable()`（不再手写 `walkable`）；加地形层（kind Terrain，`terrains` 大面积 1，(20..23, 40..43) 为 2，地形 2 `blocking=true`）→ 地形位参与合并；测量循环内固定帧 `f ∈ {60,180,300,420,540}` 对三道墙的门洞 (16,8)(32,8)(48,8) 与柱 (8,4)(24,4)(40,4)(56,4) 调 `SetBlockedRuntime` 交替置 / 清。
- 档位：`tools/replay-golden.sh` 增 `tilemap`（`bin = Samples/bench-td-flow/lemon-bench-td-flow`，`args = --followers 1000 --frames 600 --threads 1`，`gold = m14-b2-tilemap.rpl`，`needle = mismatches=0`），默认档列表加入；金档 `tests/replay-golden/m14-b2-tilemap.rpl`（录制 → 自回放 PASS ×2）；`tools/gate.sh` `AREA_TABLE` 的 `full` / `sim` / `serial` / `gold` 行回放列加 `tilemap`，`:340` 强制回放列表同步。三旧档零重录（零 tilemap 实例）。

## 4. 文件级分解

### TB-②a 地形层

| 任务 | 文件 | 内容 |
|---|---|---|
| T1 数据 | `Engine/ECS/Tilemap.h` · `Engine/CMakeLists.txt:31-33` | §3.1 字段与助手；加 `ECS/TerrainDerive.cpp` |
| T2 派生 | `Engine/ECS/TerrainDerive.h` / `.cpp`（新） | §3.2 三函数；头注引 ADR-029 D1/D2/D4 + spike §2 |
| T3 校验 | `Engine/Assets/TilesetAsset.cpp:117-148` | `level` 集内唯一：`tileset: terrain level duplicate`（校验族 14 → 15） |
| T4 解析 | `Engine/Assets/PlayCaches.cpp:268-378` · `PlayCaches.h:59-68` | §3.5；契约注释补地形层 |
| T5 存档 | `Engine/Serialization/SceneArchive.cpp:386-405` / `:500-628` · `SceneArchive.h:8-11` | §3.4 kind / terrains 键；头注 v3 形状补两键 |
| T6 哈希 | `Engine/ECS/StateHash.cpp:89-102` | §3.4 地形块（tag 1） |
| T7 渲染 | `Engine/Renderer/SceneExtractor.h:64-73` · `.cpp:110-202` | §3.3 chunk 平面 |
| T8 SDK | `Engine/Scripting/ScriptHost.h:219` · `ScriptHost.cpp:665-671` / `:731-734` · `dotnet/Lemon.SDK/NativeApi.cs:93` / `:134-144` / `:565-571` · `Tilemap.cs:37-43` | §3.6 槽 63 + 双侧尺寸钉 |
| T9 编辑器闸 | `Editor/Layers/TilemapLayerOps.cpp:201-213` | `ClearLayer` 按 kind：地形层清 `terrains`（全 0）+ 全量重派生 + 显示 chunk 全 bump；普通层逐字不变 |
| T10 单测 | `tests/engine/TilemapTests.cpp` · `RendererTests.cpp` · `EditorTests.cpp:2252-2503` | 见下方「单测清单 A」 |
| T11 script-tests | `tests/script/main.cpp:3260-3349` · `Engine/Scripting/dotnet/TestScript/TestScript.cs:1606-1636` | 夹具加地形层 id 3（kind Terrain，`terrains` 手种，`terrainDefs` 手种 1 项，`resolved=true`）；探针加 `GetTerrain` 四调用（已设 / 未设 / 越界 / 普通层 id → 0）；期望串同步；事件码仍 1261 |
| T12 冒烟 | `Editor/App/EditorAppSmokeTilemap.cpp` · `Editor/App/EditorApp.h:873-895` | 见下方「冒烟扩展 A」 |

**单测清单 A**（全部注册进 `RunTilemapTests()` / `RunRendererTests()` 对应位置；期望值写死，不用实现反推）：

| 测试 | 钉什么 |
|---|---|
| `TestTerrainDeriveCases` | 16 码逐例：以 5×5 全 1 的地形层挖出单格 / 单边 / 角 / 对角布局，断言指定显示格的 `code`（经 `displayTiles == tiles[code]`，夹具 `tiles[i]=i`）；未设格四邻 → `kNoTile` |
| `TestTerrainDeriveLevels` | 三地形 grass(2) / dirt(1) / water(0)（夹具按 spike 真值截一小块）：指定显示格三级码——例：单格 water 居中 → L0 码 15、L1 码 0（无实例）、L2 码 0；2×2 棋盘 → L1 码 6 / 9 |
| `TestTerrainIncrementalClosure` | 全量派生后改一格 → `DeriveTerrainDisplayAt` 结果与「改后全量重派生」逐字节同；`changedTiles ≤ 4`；`bumpedChunks` 恰为触及显示 chunk 数；其余 chunk `chunkEpoch` 不变 |
| `TestTerrainBorder` | W×H = 4×3 → 显示 5×4；`displayChunks = 1×1`；20×20 → 显示 21×21 → 2×2 chunk；四条边显示格码按图外 = 未设 |
| `TestTerrainDeterminism` | 两次独立构造 → `displayTiles` 逐字节同、`ComputeStateHash` 同 |
| `TestTerrainArchiveRoundtrip` | 地形层 + 普通层 Save → Parse 同；`kind` 缺省 = Tiles；地形层带 `tiles` 拒；普通层带 `terrains` 拒；`kind:"foo"` 拒；普通层-only 档输出不含 `kind` / `terrains` 键 |
| `TestTerrainStateHash` | 改一格地形 → 哈希变；**普通层-only 2×2 夹具哈希 = 改动前常量**（先在改动前跑一次取值写死）；无 tilemap 场景哈希不变 |
| `TestTerrainResolve` | `FakeTilemapSource` 带 `terrains` → `terrainDefs` 按 (level,id) 排序；`displayLevels.size()==defs`；格 id ∉ defs → `resolved=false` + `st.outOfDomain` 计数；`TestTilesetSheetParse` 增「重复 level 拒载」 |
| `TestTerrainChunkRender`（RendererTests） | 手种已解析地形层（1 子层，cell 32）：显示格 (1,1) 的 renderable `posX==32 && posY==32`（**不是 64**）；码 0 格无实例；子层 order = `layer.order + k`；预算 4/帧照旧；`TestTilemapChunkRender` / `TestTilemapLayerRender` 零改且绿 |
| `TestTerrainLayerBrushNoop`（EditorTests） | 地形层上 `PaintCell / PaintRect / FloodFill` 全返回 `{0,0}` 且 `terrains` 不变；`ClearLayer` 清空 `terrains` 并 bump 显示 chunk |

**冒烟扩展 A**（`--smoke-tilemap`，13 → 15 项）：

- 夹具：新图集 `terrain.png` 128×128（4×4 格 × 32px，16 格各一纯色）+ `.meta`（`importer.slice = grid, cell [32,32], frames [4,4]`，形状照抄 `Samples/Assets/sheet-grass/*.png.meta`）+ `terrain.tileset`（`sheet` + 16 瓦 + `terrains[0]{id 1, level 0, blocking false, tiles [0..15]}`，即 **瓦下标 = 四角码**，调色板第 c 格颜色 = 码 c）；`Map.scene` 加层 `{"id":4,"name":"Terrain","kind":"terrain","order":20,"collision":false}`，地形格：x∈[8,11] ∧ y∈[3,6] = 1，其余 0。
- 期望（`displayLevels[0].displayTiles[vy·41+vx]`）：(10,5)=15、(8,3)=8、(7,2)=kNoTile、(12,5)=5。
- 探针（世界坐标经既有 `WorldToScreen` + `Near 24`）：P1 (320,160) = 码 15 色；P2 (248,88) = 码 8 色（显示格 (8,3) 左上象限——旧格心口径下该点落在未设格，**半格偏移判别点**）；P3 (224,64) = 地面色（同 (80,80) 探针值）；P4 (384,160) = 码 5 色。先打印五点屏幕坐标确认在渲染目标内，落不下改等价点并在报告写明。
- 新旗标：`terrainDerived`（四期望值 + `resolved` + `TerrainPlaneCount()==1`）、`terrainPixels`（P1–P4）。既有 13 项与五探针零改。
- 帧预算：地形子层 +6 chunk → 全图 24 chunk / 4 每帧 = 6 帧；f60 / f78 采集前断言 `LastChunkRebuilds()==0`，否则后移采集帧（回归 `--frames 240` 内有余量）并报告。

### TB-②b 阻挡层

| 任务 | 文件 | 内容 |
|---|---|---|
| T13 数据 | `Engine/ECS/Tilemap.h:133-178` 及结构体 | §3.7 `blocked` + 四位 + 两条合并路径 + `SetBlockedRuntime` |
| T14 存档 | `Engine/Serialization/SceneArchive.cpp:386-405` / `:500-628` | §3.4 `"blocked"` 键（缺省不写；解码全零保持空） |
| T15 哈希 | `Engine/ECS/StateHash.cpp` | §3.4 阻挡块（tag 2） |
| T16 SDK | 同 T8 三处 + `Tilemap.cs` | §3.8 槽 64；双侧尺寸钉 63 → 64 |
| T17 单测 | `tests/engine/TilemapTests.cpp` | 见下方「单测清单 B」 |
| T18 script-tests + 冒烟 | `tests/script/main.cpp:3260-3349` · `TestScript.cs:1606-1636` · `EditorAppSmokeTilemap.cpp` · `EditorApp.h` | 见下方 |
| T19 金回放 | `Samples/bench-td-flow/main.cpp` · `tools/replay-golden.sh:17-24` / `:31-39` · `tools/gate.sh:117` / `:119` / `:166` / `:340` · `tests/replay-golden/m14-b2-tilemap.rpl`（新） | §3.9 |

**单测清单 B**：

| 测试 | 钉什么 |
|---|---|
| `TestBlockedArchive` | `"blocked"` 键 Save → Parse 同（仅手绘位）；无手绘位不写键；解码值 > 1 拒；全零档 → `blocked` 为空 |
| `TestBlockedMerge` | 无碰撞层但有手绘位 → `collisionActive==true`、该格 `walkable==0`；清掉 → 真变 bump 恰 +1；重复写同值不 bump；`collisionEpoch` 真变才变 |
| `TestBlockedPlanesIndependent` | 手绘位 + 运行时位同格：`SetBlockedRuntime(…, false)` 后该格仍阻挡；运行时清完手绘仍在 → `blocked[i]==kBlockHand`；再清手绘 → 全零 → `blocked` 释放为空 |
| `TestBlockedTerrainBit` | 参与碰撞地形层 `blocking=true` 地形 → `kBlockTerrain` 置位、`walkable==0`；该层 `collision=false` → 位清、可走；`RecomputeWalkableAt` 与 `RebuildMergedWalkable` 结果逐字节同 |
| `TestBlockedHash` | `blocked` 为空 → 与无阻挡基线哈希同（零字节）；置位 → 变；清空释放 → 回到基线 |
| `TestBlockedRuntimeWrite` | 成批 3 格置位返回 3、`collisionEpoch` +1（非 +3）；越界下标跳过；`count==0` / `cells==nullptr` 返回 0 不崩；孪生世界同序列写入 → 逐帧哈希同 |
| 既有 `TestTilemapMergedWalkable` / `TestNavLayerCollisionGate` / `TestVerifyMovementMergedLayers` | 零改且绿 |

**script-tests 扩展**（不加行为、不动 38 计数；事件码仍 1261，期望串加段）：`SetBlocked((0,0)) true` → 同帧 `IsWalkable(0,0)==false`；`false` → `true`；夹具预置手绘位 (1,1)（`blocked[5]=kBlockHand`）→ 运行时清 (1,1) 后 `IsWalkable(1,1)==false`（来源独立）；`SetBlockedRect(0,0,2,2,true)` 返回真变格数；越界 `SetBlocked(9,9,…)` 返回 0；`GetTerrain` 段随 T11。

**冒烟扩展 B**（15 → 17 项）：夹具 `"blocked"` 键置 (20,18) 一格；`blockedHandWalk` = 编辑态 `WalkableAt(20,18)==false ∧ collisionActive`；`blockedPlayMerge` = Play 态同判 + `nav.walkable` 同步（既有 f71 首建后取）。

## 5. 裁决点（**D-②-1..12 已追认 2026-12-02（零翻案，[追认 DevLog](../../DevLog/2026-12-02-m14-b2-ratify.md)）**；开工 check-in 未获答复 → 按推荐先行 → 用户事后追认）

| 编号 | 决策 | 推荐 | 备选与代价 |
|---|---|---|---|
| D-②-1 | 范围切法 | **②a + ②b 同批、两段任务书串行**；②a 落地 > 1.8k 行触发拆批（②b 另立批文件） | 只开 ②a：②b（含运行时写接口 + 第 64 槽）另开；②a+②b 数据面：写接口推批③ 前置 |
| D-②-2 | 阻挡多写入方 | **来源位平面**（一格一字节：手绘 / prefab / 运行时 / 地形四位） | 单 bit + 重算（手绘与 prefab 重叠仍歧义）；单 bit 后写覆盖（误清，登记限制） |
| D-②-3 | 阻挡 ∘ solid 合成式（D11 留批②） | **叠加式** `walkable = !solid ∧ blocked==0` | 三态覆写（可解 solid）——与 D11「每格一位阻挡标记」不符，否决 |
| D-②-4 | 地形等级唯一性 | `.tileset` **解析拒载重复 level**（校验族 14 → 15） | 解析期取最小 id + WARN：静默误用 |
| D-②-5 | 显示子层排序 | **`order = layer.order + 子层序`** | 同 order 靠池序——LIFO 空闲表（`Renderable.cpp:38-40`）下重烘即翻乱，否决 |
| D-②-6 | 地形层形状 | **`layers[]` 增 `kind:"terrain"` + `terrains`（u32 RLE 复用）**，`tiles` 互斥 | 普通层加 `terrains` 旁键：真值与手摆瓦混在一层，笔刷语义打架 |
| D-②-7 | StateHash「地形定义引用」 | **= `tilesetGuid` + 格内 id**（与 `tileSolid` 不入哈希同口径） | 定义表 (id,level,blocking) 入哈希：读的是资产态非场景态，未解析场不可得 |
| D-②-8 | SDK 两槽形状 | 查询 `GetTerrain(x,y,layerId)`（0 = 首个地形层）+ 写 `SetBlocked(cells[],n,set)` **同步落地** | 写走帧末 staging：多一套缓冲，确定性等价 |
| D-②-9 | 金回放新档 | **第 4 档 `tilemap` 挂 `bench-td-flow --record/--replay`**，夹具改走真合并路径 | 独立 `lemon-bench-tilemap`（多一目标）；本批不录（枢纽 §4「批② 起」改口） |
| D-②-10 | vtable 机器钉 | **`static_assert` + C# `HandshakeSelfTest` 尺寸检查**（双侧钉 64） | 维持人工双侧 grep（M12 批③ 口径） |
| D-②-11 | 未设格口径 | 地形 0 = **空显示**（不画） | 等同级 0 地形：D2「等级 0 满铺」的另一读法，但与「作者画了才显示」相悖 |
| D-②-12 | 半格偏移落点 | **`CellCenter` 不动，新增 `DisplayCellCenter`** | 改 `CellCenter`：SDK `CellToWorld` 与 hover / 流场箭头全部漂移 |

## 6. 验收判据映射（[M14.md §2](./M14.md) 批② 行）

| 判据 | 载体 |
|---|---|
| 16 例逐例钉板 | `TestTerrainDeriveCases` |
| 增量闭包 4 格 | `TestTerrainIncrementalClosure` |
| 边界一圈 | `TestTerrainBorder` + 冒烟 P3 |
| 等级派生 | `TestTerrainDeriveLevels` |
| 确定性 | `TestTerrainDeterminism` + `TestBlockedRuntimeWrite` 孪生 + 金回放 `tilemap` 档 |
| 空态零字节哈希 | `TestTerrainStateHash` + `TestBlockedHash` |
| 阻挡层单测（读写 / 合成 / 确定性） | `TestBlockedMerge` / `TestBlockedPlanesIndependent` / `TestBlockedTerrainBit` / `TestBlockedArchive` |
| 运行时写接口 script-tests | `TestTilemapChannel` 扩段（SetBlocked ×4 + GetTerrain ×4） |
| `--smoke-tilemap` 扩 | 13 → 17 项 |
| 金回放旧档零重录 | 三旧档 `mismatches=0`；新档 `m14-b2-tilemap.rpl` 自回放 PASS |
| bench 不回退 | `bench-td-flow` 门禁 `nav_avg ≤ 2ms` 不动；`bench-tilemap-layers` 96²/128²/256² 同会话 A/B 对照 M12 批④（0.83 / 1.93 / 9.87ms）；bench-combat-50k 不回退 |
| 门禁 | 每任务 l0；TB-②a 收尾 l1（sim / serial / renderer / script / unit / unit-script / ed-tile / ed-tilemap + 三档回放）；TB-②b 收尾 l1 含 `tilemap` 档；批收口 l2 |

## 7. 不变量与风险

- 非地形层零 diff：`TestTilemapChunkRender` / `TestTilemapLayerRender` / `TestTilemapStateHash` / `TestTilemapMergedWalkable` / `TestNavLayerCollisionGate` 零改且绿；普通层-only 存档输出与哈希逐字节不变（D-①-9 不承诺旧档兼容，但「增量键缺省不写」是落地纪律）。
- 三旧档零重录（金档零 tilemap 实例 → 哈希零字节）；`CellCenter` / `CellToWorld` 不变；`tiles[]` append-only 不变；47 类冻结不动；chunk 预算 4/帧不动。
- 风险 1：地形层首铺时间 ∝ 子层数（3 级 = 3 倍 chunk）——按 ADR-027 D12 触发口径登记，不顺手改预算（会动 `TestTilemapChunkRender` 断言）。
- 风险 2：`static_assert` 钉死槽数——后续加槽必须同步改钉（这是目的，不是副作用）。
- 风险 3：`bench-td-flow` 夹具改造改变其导航负载——`nav_avg ≤ 2ms` 门禁数字须同会话 A/B 复核；回退则先减 door 格集再议。
- 风险 4：编辑器 overlay（hover 框 / 流场箭头）仍按格心画，与半格偏移的地形瓦差半格——**批③ 视口对齐项**，本批登记不动。
- 移交批③：地形笔接 `DeriveTerrainDisplayAt` + Undo；阻挡笔刷写 `kBlockHand`（经 `SetBlockedHand`，批③ 增）；叠加显示按四位着色；prefab 脚占地写 `kBlockPrefab`；层级面板地形层标识；`TilePalettePanel` 对地形层的提示文案。
- 砍单顺序（超限从前往后砍）：金回放第 4 档 → 冒烟 P4 → `ClearLayer` 按 kind → 重复 level 校验（降级 WARN）→ script-tests 扩段（降为单测）。
- 规模预估：②a ≈ 1.25k 行（Engine ≈ 500 / SDK ≈ 80 / 测试 ≈ 600 / 冒烟 ≈ 180）；②b ≈ 0.75k 行；合计 ≈ 2.0k，贴批上限。

## 8. 执行方式（2026-12-01 开工：独立 worktree `build/worktrees/m14-b2`，detached @ `8e7b21f`，构建树 `build/worktrees/m14-b2/build/mac`；批收口后由主会话以 `git diff` 形式拷回主树——与 M9 S8 在途改动重叠文件 3-way 应用）

- 前置：worktree ✅（干净）；全新 configure 带 `CPM_SOURCE_CACHE=~/.cache/Lemon-CPM`。
- 任务书：TB-②a（T1–T12）→ 主会话逐行审核 + 补充轮 → 规模复核 → TB-②b（T13–T19）→ 审核。两段**串行**（共改 `Tilemap.h` / `SceneArchive.cpp` / `StateHash.cpp` / `ScriptHost.*` / `Tilemap.cs` / `EditorAppSmokeTilemap.cpp` / `tests`）。
- 提交单元（提交由用户下令）：(a) ②a Engine 数据 / 派生 / 存档 / 哈希 / 解析 / 渲染 + 单测；(b) ②a SDK 查询槽 + script-tests + 编辑器闸；(c) ②b 阻挡层 Engine + SDK 写槽 + 单测 + script-tests；(d) 冒烟扩 + 金回放第 4 档 + gate 映射。文档另成一笔。
- 门禁：每任务 l0；TB-②a 后 l1（`tools/gate.sh l1 --base 8e7b21f`，三档回放零重录）；TB-②b 后 l1 含 `tilemap` 档；批收口 l2（`ci-daily.sh` 全量 + 四档回放 + bench）。
- 子智能体：`deepseek-implementer` 按任务书落代码与测试、跑指定验证、交结构化报告；不提交、不改文档、不扩范围。评审不委派。
- 落账（主会话）：[开工 DevLog](../../DevLog/2026-12-01-m14-b2-kickoff.md) · 收口 DevLog · ADR-029 实施注记（D3 形状 / D5 合成式 / D6 子层 order / D10 槽位记账 64）· ADR-018 槽位 · 02 / 03 / 04 / 05 / 06 落地注 · `tests/replay-golden/README.md` 新档行 · 09 §6.8。
- §2 行号以 HEAD `8e7b21f` 为准；开工日 T0 复核一次（按函数名定位为准）。

## 9. 执行记录

### 9.1 TB-②a 地形层 ✅ 机器面 2026-12-01（主会话逐行审核通过，无阻塞项）

- **落地**：25 文件 +1345/−109 + 新文件 `TerrainDerive.{h,cpp}` +222 → **1,676 改动行**（Engine ≈ 730 / Editor ≈ 170 / SDK ≈ 70 / 测试 ≈ 710），低于 1.8k 拆批线。
- **门禁（worktree）**：单测 **37,156（+109）** / ctest 2/2 / script-tests 2,157 持平（扩既有探针，38 行为与事件码 1261 不动）/ `--smoke-tilemap` **13 → 15 项**（`terrainDerived` 四期望 + 预算收敛；`terrainPixels` P1–P4，`--validate` 连跑 2 次 PASS，四探针屏幕坐标均落 RT 2581×1452 内）/ **l0 10/10（37.8s）** / **l1 回归 54/54（6m52s）+ 金回放三档 3/3 mismatches=0（script 31s · sim-st 154s · sim-mt 86s，旧档零重录）** / bench-survivor 86 fps。
- **任务书纠错（执行者按代码事实纠正，主会话独立手算复核）**：T10 样例期望值把显示格放在世界格**左上**（镜像），公式口径是右下——单格 (2,2) 的显示格 (2,2) 四角只有 c3 在格内 → **8**（非 15）、(3,2)=4、(2,3)=2、(3,3)=1；整行 y=2 → 12 个非空显示格；2×2 块 → 9 格（边 10 / 12）；三等级例显示 (1,1) → 15/7/7、(2,2) → 15/14/6。冒烟四期望 (10,5)=15 / (8,3)=8 / (7,2)=空 / (12,5)=5 与公式一致未受影响。教训：**双网格期望值一律按四角公式手算，不要凭直觉「块中心」**。
- **执行者合理偏离**：① RtUi 文本槽 48B（截断 47 字符）→ 地形段独立第二槽 `tmapg`；② `ClearLayer` 地形分支补全量重派生（批文件 T9 口径，任务书漏写）；③ 新增 `ViewportRenderer::LastTilemapChunkRebuilds()` 访问器供冒烟预算断言；④「采集前预算收敛」并入 `terrainDerived`（不增第 16 旗标）。
- **非阻塞备注**：`TestTerrainStateHash` 普通层常量 `14996094174539115153` 取自改动后构建（独立性由「tag 1 只在地形分支」的结构 + 既有 `TestTilemapStateHash` 敏感性集兜底）；id → 定义查表在 `PlayCaches.cpp`（二分）与 `TerrainDerive.cpp::IdLookup` 各一份；`DisplayChunkCounts` 的层参数当前未用；回归步标签仍写「tilemap 3-layer stack」（收口随 T19 一并改）。

### 9.2 TB-②b 阻挡层 ✅ 机器面 2026-12-02（主会话逐行审核通过 + 补充轮）

- **落地**：相对 ②a 结束态 **+778 / −39**（T13–T19 + 补充轮）——`blocked` 来源位 + `MergedAt` 共用的两条合并路径 + `SetBlockedRuntime`；`"blocked"` 存档键（仅手绘位，`maxVal=1`）；哈希 tag 2（门 = 任一位）；槽 64 `tilemapSetBlocked` + C# 三重载；`FindTerrainDef` 共享助手；`bench-td-flow --record/--replay` + 夹具改真合并路径 + 固定帧序门格置清；`replay-golden.sh` 新档 `tilemap` + `gate.sh` 四行回放列；单测六个 `TestBlocked*`；script-tests 第三槽 `tmapb`（`b1F1T0F330` / 无图 `b0T0T0T000`）；冒烟 15 → 17 项。
- **补充轮（主会话审核提出）**：`Tilemap.SetBlocked(x,y)` 越界守卫、`SetBlockedRect` 溢出守卫 + 2D 域检过滤（极端入参 int 溢出别名到合法格）；回归步标签更新。
- **执行者合理偏离**：`FindTerrainDef` 在 `Tilemap.h` 加前置声明（`TerrainDerive.h` ↔ `Tilemap.h` 头循环）；`SetBlockedRuntime` 先归一再算 `newActive`（避免清掉最后一位后 `collisionActive` 残留）；回放 threads 取档头值；录制行也打印 `replay=PASS` 便于自证。
- **门禁**：见 [收口 DevLog §2](../../DevLog/2026-12-02-m14-b2-terrain-blocking-layers.md)——最终树 l0 10/10 · l1 回归 52/54（两红 = `pill` 既有抖动位，隔离 3/3 绿）+ 四档 4/4 · **l2 rc=0** · bench A/B 零回退。

### 9.3 对账

[M14.md §2](./M14.md) 批② 行出口判据**全部 ✅**：16 例逐例钉板 / 增量闭包 4 格 / 边界一圈 / 等级派生 / 确定性 / 空态零字节哈希（`TestTerrain*` 八件 + `TestBlockedHash`）· 阻挡层单测读写 / 合成 / 确定性（`TestBlocked*` 六件）· 运行时写接口 script-tests（`TestTilemapChannel` 扩段）· `--smoke-tilemap` 扩 · 金回放旧档零重录 + 新档首录 · bench 不回退。与判据载体的出入：T10「`TestTerrainStateHash` 改动前常量」取自改动后构建（§9.1 备注）；冒烟「采集前预算收敛」并入 `terrainDerived` 而非独立旗标。
