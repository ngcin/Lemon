# M12 批③ —— 多层数据面：layers[] + 哨兵 + 场景 v3 + 逐层解析 + SDK 扩展

Status: **机器面完成 ✅ 2026-11-28**（开批 2026-11-28，同会话收口）——单测 **36,036** / script-tests **2,157** / ctest **4/4** / 金回放三档 `mismatches=0` / `--smoke-tilemap` / `--smoke-tile` PASS / 回归 quick **9/9** / 回归 full **47/48**（唯一红 = nsi-template 本机 makensis 3.13 环境坏）；vtable **62**。**D-③a–g 已追认 2026-11-28（[追认](../../DevLog/2026-11-28-m12-b1-b4-ratify.md)，零翻案）；真人观感 = 用户窗口**。事件流水与实测明细 = [DevLog](../../DevLog/2026-11-28-m12-b3-multilayer-data.md)。

> 设计基准 = [ADR-027](../../ADR/ADR-027-Tilemap-Layers.md) D1/D2/D4/D5/D6/D7/D8/D9 + S1–S4；枢纽页 = [M12.md](./M12.md) §2 批③ / §4 验收映射；前置 = [批①](./2026-11-27-b1-exact-sort.md) / [批②](./2026-11-28-b2-ysort.md)（均已机器面收口）。
>
> **不在本批**：编辑器图层行 / 图层选中态 / 图层条 / 检查器图层页（批⑤）；三层叠放冒烟与合并碰撞真值表演示夹具（批④）；流场成本重测与视口外 chunk 跳过（批④）；`empty` 键 UI 退役与擦除改哨兵（批⑤——本批只保证哨兵数据面与守卫）。
> **本批必须让既有单层世界逐位同**：v2 档迁 v3 后画面与碰撞等价；金回放三档零重录；`--smoke-tilemap` / `--smoke-tile` 绿；vtable 61 → 62。

## 1. 目标与契约

**数据形状（ADR-027 S1，实现名微调）**：

```cpp
constexpr uint32_t kNoTile = UINT32_MAX;

struct TilemapLayer {
    // 入档
    uint32_t id = 0;              // 稳定身份（D2；1 起，只增不复用）
    std::string name;             // 非空唯一
    uint64_t tilesetGuid = 0;
    int16_t order = -32768;       // 普通排序值（D3）
    bool collision = true;
    bool enabled = true;
    std::vector<uint32_t> tiles;  // w×h；kNoTile = 未画（D4）
    // 派生（不入档不入哈希）
    bool resolved;
    std::vector<uint32_t> tileSpriteIds;
    std::vector<uint8_t> tileSolid;
    std::vector<uint32_t> tileGroups;
    bool hasAutotile; uint32_t autotileGroup; std::vector<uint32_t> maskToTile;
    uint32_t emptyTile;           // 遗留键快照（照读，无行为）
    std::vector<uint32_t> chunkEpoch;
};

struct TilemapData {
    uint32_t w, h, cell;
    std::vector<TilemapLayer> layers;  // 数组序 = 层级列表序
    uint32_t nextLayerId = 1;
    // 合并派生
    std::vector<uint8_t> walkable;     // D5 合并
    bool collisionActive;              // 至少一个「参与碰撞 ∧ 启用 ∧ 已解析」层
    uint32_t collisionEpoch;           // 合并碰撞面代数（NavSignature 输入）
    uint32_t resolveEpoch;             // 内容/解析代数（chunk 脏判）
    uint32_t chunksX, chunksY;
    NavField nav;
};
```

**语义**：
- 一格可走 = 所有「参与碰撞 ∧ 启用 ∧ 已解析」层在该格都非 solid 且非哨兵；无此类层 = 钳制旁路（口径同现网「未解析」）。
- 某层 tileset 查无 / 不可读 / 坏档 / 瓦号越域：只降级该层（不渲染不碰撞，红字带层名）；其余层照常。缺 tileset 的碰撞层按「全可走」处理。
- 未画格：可走、不建渲染实例、自动瓦邻居视为断开；擦除与新建整图哨兵归批⑤ 的编辑器面，本批先把数据/解析/渲染/自动瓦/哈希全链打通（`--smoke-tile` 继续走遗留 `empty` 键，保证存量流程绿）。
- `StateHash`（D7）= `w,h,cell,layerCount` + 按数组序逐层 `collision, enabled, tilesetGuid, tiles 原始字节`；name/order/id/lock 不入哈希；无图仍零字节。
- 场景档 v3：`tilemap.layers[]`；`layers` 为空 = 无 tilemap。v2 单层段迁移为 `{id:1, name:"Ground", order:-32768, collision:true, enabled:true, tiles}`；v1 → v3 逐级直通。
- SDK：`tilemapInfo(w,h,cell,layerCount)`、`tilemapGetTile(x,y,layerId)`（layerId 0 = 数组首层）、`tilemapLayerId(name)`（新槽）；`tilemapIsWalkable` 签名/语义不变；vtable 61 → 62。

**不变量**：单层 v2 档迁移后 `walkable` / 渲染 chunk 内容 / 碰撞逐位等价；无图金档零字节；组件布局不变；面板集冻结。

## 2. 文件级分解

行号为改前近似值。

| 文件 | 行（改前） | 改动 |
|---|---|---|
| `Engine/ECS/Tilemap.h` | 全文 | `kNoTile` / `kTilemapMaxLayers` / `TilemapLayer`；`TilemapData` 去单层字段，加 `layers/nextLayerId/collisionActive/collisionEpoch`；`LayerAt/By*` 查询；`TileAt(x,y[,layerId])`；合并 `WalkableAt`；`RebuildMergedWalkable` / `RecomputeWalkableAt` |
| `Engine/ECS/TilemapAutotile.h/.cpp` | 全文 | 自动瓦函数加 `TilemapLayer&` 参数；落笔后同步合并 walkable + `collisionEpoch`（仅碰撞面真变） |
| `Engine/ECS/StateHash.cpp` | 84–94 | D7 哈希面（layerCount + 逐层四元组 + tiles 原始字节） |
| `Engine/ECS/NavField.h/.cpp` | 31–34 等 | `NavSignature` 地形代数改 `collisionEpoch`；注释同步 |
| `Engine/Systems/Systems.cpp` | 808–866 / 1086–1120 | Navigation 早退/建场改 `HasResolvedLayer`；Movement 钳制改 `collisionActive` + 合并 `WalkableWorld` |
| `Engine/Assets/PlayCaches.h/.cpp` | 51–66 / 264–342 | 逐层解析：一次性 tileset 路径表；逐层快照/降级/越域；合并 walkable；`collisionEpoch` 仅真变时 bump；nav 仅在碰撞面变化时清 |
| `Engine/Serialization/SceneArchive.h/.cpp` | 1–30 / 382–393 / 483–596 / 668–696 / 703–755 | v3 Save/Parse（layers[]）；`kSchemaVersion=3`；`Migrate` 逐级（case 1 → v2、case 2 → v3）；Staged 承载；空 layers = 无图 |
| `Engine/Renderer/SceneExtractor.h/.cpp` | 61–71 / 111–175 | 逐层 chunk 通道（`tileChunksByLayer_`）；层 order / enabled / resolved 门控；哨兵与悬空瓦不建实例；旧图释放 |
| `Engine/Scripting/ScriptHost.h/.cpp` | 209–215 / 636–658 / 660–713 | 三槽签名扩展 + 新槽 `tilemapLayerId`；空宿主/未解析降级；vtable 62 |
| `Engine/Scripting/dotnet/Lemon.SDK/NativeApi.cs` | 85–92 / 539–558 | 镜像签名 + `TilemapLayerId` |
| `Engine/Scripting/dotnet/Lemon.SDK/Tilemap.cs` | 全文 | `TryGetInfo` 4 出参（保留 3 出参重载）、`GetTile` 3 参（保留 2 参）、`LayerId(name)` |
| `Engine/Scripting/dotnet/TestScript/TestScript.cs` | 1599–1626 | TilemapProbe：两层夹具 / 层数 / 按层取瓦 / `LayerId` 三态 |
| `tools/packager/main.cpp` | 638–640 | 悬空引用检查遍历 `tilemap.layers[].tileset` |
| `Editor/Templates/TdTemplateGen.cpp` | 107 / 499–503 | 场景段 v3 + layers[]（prefab 版本同步 3） |
| `Templates/tower-defense/` | 6 文件 | `--gen-td-template` 重生成（场景 v3 + 5 个 prefab 版本 3）——`td-template regen` 逐字节同源 |
| `Editor/Interaction/TileBrush.h/.cpp` | 全文 | 笔刷 API 先接首层（活动层 = 批⑤）；`ApplyTileChanges` 走合并 walkable |
| `Editor/Panels/TilePalettePanel.cpp` | 112–143 / 700–756 | 新建图 = 单层 `{id:1,name:"Ground",order:-32768}`；面板显示/工具接首层 |
| `Editor/Panels/ViewportPanels.cpp` | 303–374 / 482–503 | 笔刷/取色/流场 overlay 接首层 + 合并 walkable |
| `Editor/App/EditorAppSmokeTile.cpp` | 80–95 / 176–345 | 断言字段换首层（行为不变） |
| `Editor/App/EditorAppSmokeTilemap.cpp` | 167–183 | `resolved` → 首层/任一层解析 |
| `Editor/EditorContext.cpp` | 63 | 空白场景模板升 v3 |
| `tests/engine/TilemapTests.cpp` | 全文 | 夹具迁 layers；新增迁移/哈希面/哨兵/单层降级/越域/合并真值表/layerCount |
| `tests/engine/RendererTests.cpp` | 1538–1637 | chunk 夹具迁层；新增三层叠放 order + 哨兵零实例 + 禁用层不烘焙 |
| `tests/engine/EditorTests.cpp` | 2079–2108 等 | 笔刷夹具迁层 |
| `tests/engine/GameplayTests.cpp` | 1930–2025 | 碰撞夹具迁层 |
| `tests/script/main.cpp` | 3253–3333 | Tilemap 通道两层夹具 + 新 API 断言 |
| `docs/` | — | 批文件 · DevLog · ADR-027 状态 · 03/04/05/06 实施注记 · M12.md / WIP.md / AGENTS.md 指针 |

## 3. 步骤与出口判据

- [x] ⓪ 改前基线：单测 35,961 / script-tests 2,157 / 金回放三档 / smoke 两步（均在批② 收口记录）
- [x] ① 核心数据 + 自动瓦 + 合并 walkable + StateHash（单测先行：36,036）
- [x] ② 场景 v3：Save/Parse/Staged/迁移逐级 + v1→v3 直通 + 空层语义
- [x] ③ 逐层解析与单层降级（stats/红字带层名/越域降级/无碰撞层旁路）
- [x] ④ 消费面：Renderer 逐层 chunk + Systems 合并碰撞/流场 + 编辑器首层接线 + packager/TdTemplateGen
- [x] ⑤ SDK：C++ vtable 62 + C# 门面 + 探针 + script-tests
- [x] ⑥ 门禁：单测 / script-tests / ctest 4/4 / 金回放三档 / 回归 quick+full / `--smoke-tilemap` / `--smoke-tile` / vtable 62 双侧 grep
- [x] ⑦ 文档落账（DevLog · ADR-027 状态 · 03/04/05/06 注记 · M12/WIP/AGENTS）

**新单测（出口判据）**：
1. `v2 → v3`：单层段迁移后 `layers[0]` 字段 + tiles 原样；合并 walkable 与 v2 解析等价；Save 输出 v3。
2. `v1 → v3` 直通：单数 `script` → `scripts` 与 tilemap 段同轮升级。
3. 哈希面：layerCount / collision / enabled / tileset / tiles 敏感；name / order / id / lock 不敏感；同层异 RLE 等哈希；无图零字节。
4. 哨兵族：结构解码接受 `kNoTile`；解析期通过；合并 walkable = 可走；自动瓦邻居断开；渲染零实例；SDK GetTile = −1。
5. 单层降级：两层中一层查无/坏档/越域 → 只该层 unresolved；另一层照常；统计计数带层名告警；碰撞层全缺 = 全可走 + 钳制旁路。
6. 越域降级：合法层 + 越域层 → 合法层仍解析（原「整图拒载」改逐层）。
7. 合并真值表：3 层 × collision/enabled/resolved × 格 solid 的 AND 组合。
8. 逐层渲染：三层 order −2/0/5 包序；disabled/unresolved 层零实例；哨兵零实例。
9. SDK：layerCount / 按层取瓦 / 首层两参映射 / `LayerId` 三态 / 无图降级。

## 4. 裁决点（D-③）——已追认 2026-11-28（[追认](../../DevLog/2026-11-28-m12-b1-b4-ratify.md)，零翻案）

- **D-③a 编辑器本批接首层（活动层选择归批⑤）**。数据面已多层，但面板/笔刷/检查器仍只操作 `layers[0]`；新建图固定一层 `Ground`（order −32768，collision/enabled true）。批次边界：⑤ 再引入图层选中态与活动层。
- **D-③b 新建图仍用 tileset `empty` 键铺底 / 擦除仍写 empty（批⑤ 切哨兵）**。本批把哨兵打通数据/解析/渲染/自动瓦/SDK 全链；`--smoke-tile` 的既有作者流程不动，避免批③ 与批⑤ 的编辑器行为互相踩。ADR-027 D4 的「新建整图哨兵 / 擦除恒可用 / empty UI 退役」归批⑤ 兑现。
- **D-③c 解析安全钳**：`kTilemapMaxLayers = 1024`、总格数 `layers × w × h ≤ 16M`（64MB tiles 上限）、层名 UTF-8 ≤ 63 字节（SDK 按名桥 64B 栈缓冲）。三者均为分配炸弹防线（D-①f 先例），超过即响亮拒载；正常项目远低于上限。若用户认为层名上限应放宽，改桥缓冲即可。
- **D-③d `tilemapInfo` 的 1 = 至少一层解析成功**（不是「全部层成功」）；`layerCount` = 档内层数（含降级层）。单层缺 tileset 时旧行为是 Info=false；新行为「该层降级但图仍有可用层」时 Info=true——多层的语义收益；单层全失败仍 false。全层 disabled 但 resolved 仍 Info=true（编辑器查询维度用）。
- **D-③e `tilemapGetTile(x,y,layerId=0)` = 数组首层**（两参重载的映射）；按层查询时「层未解析」与「未画/越界/无此层」统一 −1。`tilemapLayerId` 按稳定 id 解析，未解析层也返回 id（身份与解析解耦）；空名/超长/无此层 = 0。
- **D-③f 逐层 chunk 渲染提前到本批**（原批④ 一半）：数据形状变了，渲染器必须至少按层烘焙才能让 v3 档画面等价；本批按 `layer.order` / `enabled` / `resolved` 逐层烘焙 + 哨兵零实例。批④ 保留：三层叠放夹具、合并碰撞真值表演示、流场成本重测、视口外 chunk 跳过决策、bench 对照。
- **D-③g `NavSignature` 改用 `collisionEpoch`**：改非碰撞层 / 拖序 / 重命名不触发流场重建（D5）；Resolve 后仅当合并 walkable 真变时 bump，避免同内容重解析无谓重建。

## 5. 风险与回退

| 风险 | 缓解 / 实况 |
|---|---|
| v2 档迁移后画面/碰撞漂移 | 迁移等价单测 + `--smoke-tilemap`（夹具就是 v2 单层档）+ 金回放三档 |
| 状态哈希换代误伤金档 | 三金档场景均无 tilemap（bench-sim/bench-script 程序化），无图零字节不变；有图档按 D7 换代属预期 |
| 逐层解析重复扫资产 | 一次性 guid → abs 路径表；层数通常 <10 |
| 自动瓦落笔漏同步合并 walkable | 合并重算单点 `RecomputeWalkableAt`；单测 + `--smoke-tile` 碰撞翻转 |
| 编辑器首层临时接线在批⑤ 返工 | 笔刷 API 已按 `TilemapLayer&` 设计，⑤ 只换活动层来源；本批不为首层造兼容层 |
| 层数/内存分配炸弹 | D-③c 钳；坏档响亮拒载并告警 |
| vtable 签名变更与旧 Entry 不兼容 | Entry/SDK 同仓同步构建；旧宿主不是本段约束（外部工程将重做） |

## 6. 复现 / 测量命令

```bash
cmake --build --preset mac && ./build/mac/tests/lemon-tests
./build/mac/tests/script/lemon-script-tests
./build/mac/Editor/lemon-editor --project "$(mktemp -d)" --smoke-tilemap --frames 240 --validate --no-reopen
./build/mac/Editor/lemon-editor --project "$(mktemp -d)" --smoke-tile --frames 140 --validate --no-reopen
build/mac/Samples/bench-sim/lemon-bench-sim --n 10000 --frames 18000 --threads 1 --replay tests/replay-golden/m7b-p1-sim-st.rpl
build/mac/Samples/bench-sim/lemon-bench-sim --n 10000 --frames 18000 --threads 8 --replay tests/replay-golden/m7b-p1-sim-mt.rpl
build/mac/Samples/bench-script/lemon-bench-script --n 5000 --frames 18000 --threads 1 --replay tests/replay-golden/m8b1-script.rp
tools/editor-regression.sh quick   # 再跑 full
```
