# M14 批② 收口：地形层 + 阻挡层（引擎数据面，机器面落账）

- 日期：2026-12-01 开工 → 2026-12-02 收口（机器面）
- 触发：用户「批②开工，你负责分配和审核，执行：deepseek-implementer」；开工 check-in 三问未获答复 → 裁决点 D-②-1..12 按主会话推荐先行 → **✅ 2026-12-02 已追认，零翻案**（[追认 DevLog](./2026-12-02-m14-b2-ratify.md)；[开工 DevLog](./2026-12-01-m14-b2-kickoff.md)）。
- 结论先行：① 地形层（②a）与阻挡层（②b）全部落地，**单测 37,202（+155）/ script-tests 2,159（+2）/ `--smoke-tilemap` 13 → 17 项 / vtable 62 → 64 / 金回放三档零重录 + 新增第 4 档 `tilemap`**；② **l2 rc=0**（回归 full 54/54 · bench 全过 · 四档回放 4/4）；③ bench 不回退（`bench-tilemap-layers` 三档 A/B 逐位同、`bench-combat-50k` 16.27 / 16.43 vs 16.26 / 16.30 ms）；④ 独立 worktree `build/worktrees/m14-b2` 执行，已拷回主树并**提交 `d584554` / `8503805` / `7ce7ebc`**（2026-12-02 用户「提交吧」；与在途 M9 S8 按块分离）。[批文件](../Plans/M14/2026-12-01-b2-terrain-blocking-layers.md) §3 = 落地口径，§5 = 裁决点，§9 = 执行记录。

## 1. 落地清单

**引擎数据面（`Engine/ECS/Tilemap.h` / `TerrainDerive.{h,cpp}` 新）**
- 层种类 `TilemapLayerKind{Tiles, Terrain}`：地形层 = `layers[]` 增量键 `"kind":"terrain"` + `"terrains"`（u32 RLE 复用既有编解码器，0 = 未设置），与 `tiles` 互斥；schemaVersion 维持 3（ADR-029 D3）。
- 地形定义逐层快照 `terrainDefs`（按 (level 升序, id 升序)）+ 每等级一显示子层 `displayLevels[k]`（`displayTiles` (w+1)×(h+1) + 显示 `chunkEpoch`）。
- 派生纯函数 `DeriveTerrainDisplay` / `DeriveTerrainDisplayAt`（增量闭包 4 显示格，chunk 去重升序 bump）/ `TerrainCornerCode` / `FindTerrainDef`：整数运算、id 查表 = 排序下标 + 二分、无哈希表。
- 阻挡层 `TilemapData::blocked`：**一格一字节来源位**——`kBlockHand`(1) 手绘（唯一存档位）/ `kBlockPrefab`(2) 预留 / `kBlockRuntime`(4) SDK / `kBlockTerrain`(8) 地形定义 blocking 派生；`SetBlockedRuntime` 成批写（同步落地，`collisionEpoch` 恰 +1）。
- 合成式（D11 留批② 定）：**叠加式** `walkable = !solid ∧ blocked==0`，两条路径（`RebuildMergedWalkable` / `RecomputeWalkableAt`）经共用 `MergedAt` 落地；`collisionActive = 任一参与层 ∨ blocked 有位`；「全零 → 释放」只在整图重建与成批写两处归一。

**解析 / 存档 / 哈希**
- `ResolveTilemap` 地形分支：格 id ∈ 定义域（越域该层拒载，与瓦片同款）+ 快照 + 全量派生；`.tileset` 新校验「地形 `level` 集内唯一」（校验族 14 → 15）。
- `SceneArchive`：地形层写 `kind` + `terrains` 不写 `tiles`；tilemap 级 `"blocked"` 键只写手绘位（值 0/1，`maxVal=1`），缺省不写。
- StateHash：地形层在 tiles 字节后追加 tag 1 + 长度 + 原始字节；阻挡在层数组后追加 tag 2（门 = 任一位）；**普通层 / 无阻挡零新增字节**。

**渲染（`SceneExtractor`）**：`tileChunksByLayer_` → chunk 平面列表 `tilePlanes_`（普通层一层一平面、地形层每显示子层一平面）；地形平面位置 = `DisplayCellCenter(vx,vy) = (vx·cell, vy·cell)`（半格偏移；**`CellCenter` 零改**），子层 `order = layer.order + k`（LIFO 空闲表下同级靠池序不可靠）；预算 4 chunk/帧全平面共享，普通层路径逐字不变。

**SDK（vtable 62 → 64，双侧尺寸钉）**：槽 63 `tilemapGetTerrain(x,y,layerId)` → C# `Tilemap.GetTerrain`；槽 64 `tilemapSetBlocked(cells,n,set)` → C# `Tilemap.SetBlocked(span)` / `SetBlocked(x,y)` / `SetBlockedRect`（越界与溢出守卫）；`static_assert(sizeof(NativeApiVtable)==64*sizeof(void*))` + `NativeApi.cs::HandshakeSelfTest` 同尺寸检查。

**编辑器闸**：`ClearLayer` 地形分支（清 `terrains` + 全量重派生 + 显示 chunk 全 bump）；瓦片笔刷对地形层天然 no-op（`TilemapPaintReady` 既有闸，单测钉）。**无任何新 UI。**

**工具 / 夹具**：`--smoke-tilemap` 夹具加 4×4 地形图集 + 地形层（x∈[8,11]·y∈[3,6]）+ 手绘阻挡格 (20,18)，新旗标 `terrainDerived` / `terrainPixels`（P2 (248,88) = 半格偏移判别点）/ `blockedHandWalk` / `blockedPlayMerge`；`bench-td-flow` 加 `--record/--replay`，夹具改走 `RebuildMergedWalkable`（墙 / 柱 = 手绘位 + 地形层 blocking 区）+ 固定帧序门格交替置清；`tools/replay-golden.sh` 新档 `tilemap`，`tools/gate.sh` 四行回放列 + 强制列表同步。

## 2. 门禁读数

| 项 | 读数 |
|---|---|
| 单测 | **37,202**（37,047 → +155：②a +109 / ②b +46；绊线 36,300 不动） |
| script-tests | **2,159**（+2；行为数 38 与事件码 1261 不动，扩既有探针 `tmapg` / `tmapb` 两槽） |
| ctest | 4/4 |
| `--smoke-tilemap` | **17 项**，`--validate` 连跑 2 次 PASS |
| l0（worktree） | 10/10 ×2（②a 后 37.8s / 最终树） |
| l1 ②a 后 | 回归 54/54（6m52s）+ 三档回放 3/3（script 31s · sim-st 154s · sim-mt 86s） |
| l1 最终树 | 回归 52/54——两红 = `smoke-ui` / `smoke-ui en` 的 `pill=0`（WIP 登记「pill 段合成输入抖动」既有位；本批不触该代码）→ `--only` 隔离 **3/3 绿** + l2 同树全量绿；四档回放 **4/4** |
| **l2**（`ci-daily`） | **rc=0**：回归 full **54/54** · bench-survivor 85 fps（门 ≥65）· bench-lights 193（软门禁 55）· bench-td-flow multi 0.041 / single 0.040ms（新夹具；门 ≤2ms）· 四档回放 **4/4 mismatches=0** |
| 金回放 | 旧三档零重录（零 tilemap 实例 → 哈希零字节）；新档 `tests/replay-golden/m14-b2-tilemap.rpl`（602 行：`LREPLAY1` · `seed 20261109 threads 1` · 600 帧逐帧哈希；录制 nav_avg 0.041ms / moved 1000/1000，自回放 ×2 PASS） |
| bench-tilemap-layers A/B（基线 = 未改动构建另存） | 首铺帧 27 / 48 / 192 逐位同；steady_extract 96² 0.09 vs 0.09 · 128² 0.22–0.33 vs 0.21–0.23 · 256² 0.98 vs 0.95–0.96 ms——`SceneExtractor` 平面改造中性 |
| bench-combat-50k A/B（CombatL `LEMON_COMBAT_ACTIVE=50000 --bench-scene --frames 1800`） | A = 主树二进制 16.27 / 16.43 ms（61 / 61 fps）vs B = 批② 16.26 / 16.30 ms（61 / 61 fps），`segs=4` 不变——零回退 |
| 主树 | 拷回后 l0（见文末「拷回」） |

## 3. 规模与提交

- 29 个跟踪文件 **+2123 / −148** + 新文件 `Engine/ECS/TerrainDerive.{h,cpp}`（+233）+ 金档 602 行 → **≈ 2.5k 改动行**（②a 1,676 / ②b +778）；超单批 2k 上限（批① 2.33k 同款），超出全在测试（≈ 1.1k）与冒烟 / 夹具（≈ 340）；②a 未触发 1.8k 拆批线。
- **实际提交（2026-12-02 用户「提交吧」）**——按文件集三笔代码 + 一笔文档（原计划的 (a)–(d) 四笔收成三笔：`Tilemap.h` / `SceneArchive` / `StateHash` 里地形与阻挡 hunk 交织，按 hunk 强拆风险大于收益，且 `git add -p` 交互式不可用）：
  | 笔 | 哈希 | 内容 | 规模 |
  |---|---|---|---|
  | ① | **`d584554`** | 引擎数据面 + 单测 + 编辑器闸（地形层 / 阻挡层 / 存档 / 哈希 / 渲染平面 / `ClearLayer` / 19 文件） | +1817 / −87 |
  | ② | **`8503805`** | SDK 两槽 + script-tests（vtable 64、C# 门面、双侧尺寸钉、6 文件） | +228 / −25 |
  | ③ | **`7ce7ebc`** | 冒烟扩 17 项 + 第 4 档金回放 + 门禁映射（含 `EditorApp.h` 批② 3 hunk；8 文件） | +917 / −37 |
  | ④ | docs | 批文件 / 收口 + 开工 DevLog / ADR-029 / ADR-018 / 02 / 03 / 04 / 05 / 06 / 08 / 09 / replay README / M14.md / WIP / AGENTS / user-windows | 见 `docs(m14-b2)` |
- **绿点实证（逐态复跑，worktree 检出各提交构建）**：① 构建 rc=0 + 单测 **37,202** + script-tests 绿；② 构建 rc=0 + ctest **4/4** + 单测 37,202；③ 构建 rc=0 + `--smoke-tilemap` 17 项 PASS + `tilemap` 档 PASS。批最终树证据见 §2（l2 rc=0 / 四档 4/4 / bench A/B）。
- `EditorApp.h` 批② 3 hunk（`SmokeTilemapState`）入第 ③ 笔，M9 S8 的 1 hunk（`ApplyGameUiCursor`，L438）留在工作树——两区块不重叠，逐提交检出验证时该文件在 M9 S8 之前的状态与批② 一致。

## 4. 裁决点（D-②-1..12，全部 = 主会话推荐先行，**✅ 2026-12-02 已追认、零翻案**——[追认 DevLog](./2026-12-02-m14-b2-ratify.md)）

同批串行 / 来源位平面 / 叠加式 / level 唯一 / 子层独立 order / `kind`+`terrains` 形状 / 哈希引用 = `tilesetGuid` + 格内 id / 两槽形状与同步落地 / 第 4 档挂 `bench-td-flow` / vtable 双侧尺寸钉 / 未设格 = 空显示 / `CellCenter` 不动——全表与备选见 [批文件 §5](../Plans/M14/2026-12-01-b2-terrain-blocking-layers.md)。落地后翻案代价：D-②-2（来源位）与 D-②-6（层形状）牵动存档与哈希；其余为局部改动。

## 5. 实施教训与坑（新）

1. **双网格期望值按四角公式手算，别凭直觉「块中心」**：任务书 T10 样例把显示格放在世界格左上（镜像），单格 (2,2) 的显示格 (2,2) 只有 c3 在格内 → 8 不是 15；执行者按公式纠正并把手算写进测试注释，主会话独立手算复核（批①「满瓦 (2,1)」同族教训二次出现——任务书几何量以后一律附手算过程）。
2. **`git apply --3way` 隐含 `--index`**：目标文件带在途未提交改动（主树 `EditorApp.h` + M9 S8）即 `does not match index` **整笔拒绝**；而 `| tail` 之后的 `$?` 是 `tail` 的，假 rc=0。拷回改用普通 `git apply`（hunk 区块不重叠时干净），3-way 只留给区块重叠的文件；取真实 rc 必须先落文件。
3. **LIFO 空闲表**（`Renderable.cpp:38-40`）下「同 order 靠烘焙先后」不成立——重烘后池序翻乱；多子层叠放必须各自占 order。
4. `ci-daily.sh` 输出落 `build/ci-reports/YYYY-MM-DD.log`，stdout 为空——判 l2 要读日报文件。
5. RtUi 文本槽 48B（截断 47 字符）：探针输出分段多槽（`tmap` / `tmapg` / `tmapb`），别往一个槽里塞。
6. **公开 SDK 面的坐标 / 尺寸参数一律域检**：执行者自报 `SetBlocked(x,y)` 的 `y*Width+x` 与 `SetBlockedRect` 的 `w*h` 在极端入参下 int 溢出可别名到合法格——补充轮加越界 / 溢出 / 2D 域检守卫。
7. 回归 `pill` 抖动位再现（l1 两红 → 隔离 3/3 绿 → l2 全绿）：判读顺序照纪律——先 `--only` 隔离，再同树全量，不整链重跑。

## 6. 移交批③ / 登记

- 批③a 地形笔：直接接 `DeriveTerrainDisplayAt(tm, layer, x, y)`（返回计数、bump 显示 chunk、`resolveEpoch` 单调）+ Undo；地形层新建入口（`kind=Terrain` 层的创建 / 转 kind）。
- 批③b 阻挡笔刷：写 `kBlockHand` 需新增 `SetBlockedHand`（本批手绘位只经存档进入）+ 整图归一口径沿用；叠加显示按四位着色（手绘 / prefab / 运行时 / 地形）可区分来源；prefab 脚占地写 `kBlockPrefab` + 移除时擦（D-②-2 的来源位正是为此预留）。
- **视口对齐项**：hover 框 / 流场箭头 / 矩形选区仍按格心画，与半格偏移的地形瓦差半格——批③ 地形笔开工时一并处理（批文件 §7 风险 4）。
- 层级面板地形层标识、`TilePalettePanel` 对地形层的提示文案（批③）；`DisplayChunkCounts` 的层参数未用、id → 定义查表两份（`PlayCaches` 二分 / `TerrainDerive::IdLookup`）——可在批③顺手收口，不单独开批。
- 触发登记不变：地形层首铺时间 ∝ 子层数（ADR-027 D12 触发口径）；chunk 预算不动。

## 7. 待用户

- ~~追认 D-②-1..12~~ **✅ 2026-12-02 已追认，零翻案**（[追认 DevLog](./2026-12-02-m14-b2-ratify.md)）。
- ~~提交指令~~ **✅ 2026-12-02 已提交**（§3 三笔代码 + 本 docs 一笔；在途 M9 S8 未提交改动按文件 / 区块分离——`EditorApp.h` 的 M9 S8 hunk 留在工作树）。
- 真人窗口：批② 无 UI，机器面即收口；可选目检 = 批③ 给出带地形层的样例场景后在编辑器里看渲染。

## 拷回主树

- worktree `git diff`（29 文件）→ 主树普通 `git apply`（`--3way` 因 `EditorApp.h` 在途改动整笔拒绝，见 §5.2）；`TerrainDerive.{h,cpp}` 与金档直拷。批② 文件与 worktree 逐字节同，`EditorApp.h` 仅多 M9 S8 的两行（L438 `ApplyGameUiCursor`）——批② 三 hunk 在 L874–896 `SmokeTilemapState`。
- 主树 l0 **10/10 rc=0**，单测 37,202（与 worktree 同）；build-manual rc=0。
