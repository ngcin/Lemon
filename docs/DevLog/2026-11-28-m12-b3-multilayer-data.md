# M12 批③ DevLog —— 多层数据面（layers[] + 哨兵 + 场景 v3 + 逐层解析 + SDK 扩展）

- 日期：2026-11-28
- 批文件：[2026-11-28-b3-multilayer-data.md](../Plans/M12/2026-11-28-b3-multilayer-data.md)
- 设计基准：[ADR-027](../ADR/ADR-027-Tilemap-Layers.md) D1/D2/D4/D5/D6/D7/D8/D9 + S1–S4
- 追认：D-③a–g 已追认 2026-11-28（零翻案；[追认条目](./2026-11-28-m12-b1-b4-ratify.md)）；真人观感 = 用户窗口

## 1. 结论

多层瓦片的数据面全链落地：`TilemapData.layers[]` / `TilemapLayer`（稳定 id、name、
tileset、order、collision、enabled、tiles、逐层派生缓存）、哨兵 `kNoTile`、合并
walkable、逐层解析与单层降级、StateHash D7、场景 schema v3 + 逐级迁移、渲染器逐层
chunk（order/enabled/resolved/哨兵）、Movement/Nav 合并碰撞面、SDK 签名扩展
（vtable 61 → 62）与 C# 门面、packager/TdTemplateGen 同步。编辑器本批仍只操作首层
（活动层选择归批⑤；新建图固定一层 Ground）。

## 2. 机器面

| 门禁 | 结果 |
|---|---|
| 引擎单测 | **36,036 checks OK**（35,961 → +75；含迁移/哈希面/哨兵/降级/合并真值表/逐层渲染/安全钳） |
| script-tests | **2,157 checks OK**（Tilemap 探针改两层：`L2` / 按层取瓦 / `LayerId` 三态） |
| ctest | **4/4** |
| `--smoke-tilemap` | **PASS**（夹具就是 v2 单层档 → 迁移到 v3 → Edit/Play/复原逐位同 + 三像素） |
| `--smoke-tile` | **PASS**（既有 empty 键作者流程不变；首层接线） |
| 金回放三档 | `mismatches=0`（sim-st / sim-mt / script；三档场景均无 tilemap，空态零字节不变） |
| 回归 quick | **9/9** |
| 回归 full | **47/48**（唯一红 = `nsi-template` 本机 makensis 3.13 环境坏；td-template regen/smoke 已转绿） |
| vtable | **62**（C++ 初始化 62 项；C# `NativeApi.cs` 62 个 delegate） |

## 3. 关键实现

- **数据**：`TilemapData` 持有 `layers/nextLayerId/walkable/collisionActive/
  collisionEpoch/resolveEpoch/chunksX/chunksY/nav`；每层持有入档字段 + `resolved/
  tileSpriteIds/tileSolid/tileGroups/hasAutotile/autotileGroup/maskToTile/emptyTile/
  chunkEpoch`。`HasResolvedLayer()` = 至少一层解析；`collisionActive` = 至少一个
  「碰撞 ∧ 启用 ∧ 已解析」层（Movement 钳制门）。
- **哨兵**：`kNoTile = UINT32_MAX`——解析期跳过值域校验、合并 walkable 恒可走、
  自动瓦邻居断开、渲染不建实例、SDK 映射 −1、RLE 编码 `4294967295` 往返。
- **解析**：一次性 tileset guid→path 表；逐层快照/降级（红字带层名）；越域只拒
  该层；`RebuildMergedWalkable` 只在合并面真变时 bump `collisionEpoch`（D5 流场
  重建门）；同内容重解析不 bump、nav 不清。
- **序列化**：`kSchemaVersion = 3`；Save 写 `layers[]`（空层 = 不写段）；Parse
  结构校验 id/name/order/tileset/tiles；`Migrate` 逐级（case 1 → v2、case 2 → v3，
  v1 → v3 直通）；`StagedSceneBuild` 空层 = 无图。
- **渲染**：`tileChunksByLayer_`（层数变化全量重绑）；逐层 `chunkEpoch` + `order`
  比对重烘；`enabled/resolved` 门控；哨兵/悬空瓦零实例；共享 4 chunk/帧预算。
- **运动/流场**：`MovementSystem` 用 `collisionActive` + 合并 `WalkableWorld`；
  `NavigationSystem` 用 `HasResolvedLayer`；`NavSignature` 改用 `collisionEpoch`。
- **SDK**：`tilemapInfo(w,h,cell,layerCount)`（1 = 至少一层解析）、
  `tilemapGetTile(x,y,layerId)`（0 = 数组首层；未解析/未画/无层 = −1）、
  `tilemapLayerId(name)`（新槽；稳定 id，未解析也返回）；`tilemapIsWalkable` 不变
  （合并语义）。
- **编辑器（本批边界）**：新建图 = 单层 `Ground`（order −32768，collision/enabled
  true）；笔刷/取色/删除/面板显示接首层；擦除仍走 tileset `empty` 键（批⑤ 切哨兵
  + 图层条 + 活动层 + 锁）。
- **工具**：packager 悬空 tileset 检查双读 v2 `tileset` / v3 `layers[].tileset`；
  TdTemplateGen 场景 v3 + prefab schema 3；编辑器空白场景模板 v3。

## 4. 裁决落点（批文件 §4）

- D-③a 编辑器接首层；D-③b 新建/擦除仍走 empty（批⑤ 切哨兵）；D-③c 解析安全钳
  （1024 层 / 16M 总格 / 63B 层名）；D-③d `tilemapInfo` 1 = 至少一层解析、
  layerCount 含降级层；D-③e `GetTile` layerId 0 = 首层、LayerId 未解析也返回；
  D-③f 逐层渲染提前到本批（数据形状逼的）；D-③g `NavSignature` 用
  `collisionEpoch`。

## 5. 踩坑

1. **`push_back(layers[0])` 扩容后旧引用失效**——测试里先拿 `TilemapLayer& la =
   layers[0]`，再 `layers.push_back(la)`/`pop_back()`，随后继续用 `la` 写入已释放
   内存；malloc 在下一个 `World` 构造时报 `Corruption of tiny freelist`。修法 =
   扩容后重新取引用（或先拷贝）。**通用纪律：vector 元素引用不得跨 push/pop。**
2. **`tileSolid` 是「瓦号 → solid」，不是「格 → solid」**——合并真值表夹具里写成
   `{0,0,1}` 却用 tile 值 1，导致第 2 格不挡；测试先红后改夹具。
3. **空 `layers` 的语义**：档含 `tilemap.layers: []` 合法，但等价于无图（Apply 清
   空、Save 不写段、Staged `HasTilemap=false`）。
4. **迁移逐级**：原 `case 1` 直接写 `kSchemaVersion`，升 3 后会把 v1 档直接标成 3
   跳过 v2→v3；改每级写 `fromVersion + 1`（这里字面 2/3），并补 v1→v3 直通单测。
5. **SDK 签名变更**：`tilemapInfo` / `tilemapGetTile` 是原位改签名（ADR S4 指定），
   不是纯表尾追加；Entry/SDK 必须同构建。旧外部宿主不在本段兼容约束内（《妖潮渡劫》
   将重做）。
6. **`TilemapData` 的 bool 入哈希**：显式转 `uint8_t` 再入流，避免 bool 表示/填充
   差异（与既有字段哈希惯例一致）。
7. **逐层渲染的层序变化**：`chunkEpoch` 不变但 `order` 变了也必须重烘——消费侧
   `TileChunk` 存 `order` 比对，不能只看 epoch。
8. **模板换代**：TdTemplateGen 场景升 v3 后，`Templates/tower-defense` 必须重生成
   （`--gen-td-template`），否则 full 回归的 `td-template regen` 逐字节比较红。本批
   已重生成 6 文件（场景 v3 + 5 prefab 版本 3），full 终测该步已转绿（`td-template
   smoke` 同步过）。
9. **本机高负载下的注入抖动**：full 回归窗口 load average ≈5.5 时，smoke-assets
   （`fwd`）/ anim-chain en（`create folder`/`zoom`）/ smoke-tile（`flood`/`erase`）
   出现单点红，且每次红位不同；隔离复跑均绿（assets 2/3、anim-en 2/2、tile 1/3 后
   再绿）。归因 = ImGui 注入帧时序对 CPU 争用敏感（smoke-drag/smoke-ui 同族，09
   §9）。**先看 `uptime` 再判代码回归**。

## 6. 复现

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

## 7. 下一批

批④ 多层渲染与碰撞：三层叠放夹具、合并可走性真值表演示、未画格零实例（本批已有单测，
批④ 做端到端夹具）、流场只在碰撞面变化时重建的运行时验证、多层成本在 E5 之后重测、
视口外 chunk 跳过决策、bench-combat-50k 对照。
