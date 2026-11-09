# M9 批② —— Tilemap chunk 烘焙渲染 + 碰撞网格钳制（机器面收批）

- 日期：2026-11-09
- 批文件：[2026-11-09-b2-chunk-render-collision.md](../Plans/M9/2026-11-09-b2-chunk-render-collision.md)（T0 核对 15 行证据 + T1–T10 全勾销 + D-②a–k 语义定案）
- 设计权威：[ADR-021](../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md) D1（路径 A chunk 烘焙）/D3（Scene 级落位）/D5（碰撞派生）/S3/D-② S4（SDK 面）
- 枢纽：[M9.md](../Plans/M9/M9.md) 批② 行

## 1. 交付（T1–T10，~970 行含测试）

| 面 | 内容 |
|---|---|
| 数据（T1） | `TilemapData` 派生缓存追加：`resolved`/`tileSpriteIds`（tileset 下标→spriteId 快照）/`walkable`（w×h = !solid）/`chunksX,chunksY`/`chunkEpoch`（内容侧脏代数）/`resolveEpoch` + `kTilemapChunk=16` + 内联查询 `TileAt/WalkableAt/WalkableWorld/CellCenter`（钳制/提取/SDK 三处共用单源）。派生字段不入档不入哈希（批① 哈希面 = 显式五字段不动） |
| 解析（T2） | `assets::ResolveTilemap(Scene&, const PlayCacheSource&)`（PlayCaches 新增）：Each(Tileset) 寻 guid → ParseTilesetJson → **值域二级校验**（场景 tiles < tiles 数 = 批① D-①b 第二级兑现，越界整图拒载）→ tileSpriteIds/walkable/chunkEpoch 填充。失败分级（D-②b）：tileset 查无/坏档/越界 → resolved=false（无渲染无钳制 + 红字）；个别瓦 sprite 悬空 → resolved=true + 计数（该瓦不渲染，碰撞仍依 solid） |
| 渲染（T4） | `SceneExtractor` tilemap chunk 通道：消费侧 `TileChunk{epoch,rids}` + **指针+`Scene::TilemapGen()` 双键绑定**（防 unique_ptr 释放后同址复用误判"同图"）；脏判定 = 两侧 epoch 不等，重建 ≤4/帧（下标序）；瓦 desc = layer 0/order -32768（tier 8 最低档垫底）/Alpha/Linear；quad = 格中心锚定、cell/nativePx 缩放；`LastChunkRebuilds()` 探针。编辑器（ViewportRenderer 直调）与运行时（RenderExtractSystem）同路径零第二实现 |
| 碰撞（T3） | MovementSystem 地形钳制（D-②e）：resolved tilemap 在场 → 全 Velocity 实体**轴分离滑墙**（X 先 Y 后固定序，目标格不可走弃该轴位移）；点语义；图外=阻挡；无图/未解析 = 每 tick 一次判、每实体零成本旁路 |
| 接线（T5） | 七点：编辑器 OpenScene/EnterPlay（先于 ResolvePlayScripts——Awake 可查）/ExitPlay/Recovery/结构 Undo/Play 内换场 afterBuild + lemon-game 初装/afterBuild（全部随 SceneArchive 全量装载——派生缓存不入档，快照重建必重解析） |
| SDK（T6） | vtable 60→**63** 尾追三槽：`tilemapInfo(w*,h*,cell*)→1/0`、`tilemapGetTile→int32`（-1=无图/越界）、`tilemapIsWalkable→1/0`（无图/未解析=1 真空可走 = 钳制旁路口径；图外=0）；`Lemon.Tilemap` 新门面（TryGetInfo/Width/Height/CellSize/GetTile/IsWalkable + WorldToCell/CellToWorld 纯 C# sugar 零槽，无图 (-1,-1) 哨兵）；桥作用域 = 脚本所在场景 g_scene |
| packager（T7） | CheckDanglingRefs 扩 hex 串引用形（D-②i）：.scene 的 `tilemap.tileset` + .tileset 的 `tiles[].sprite`（HexToGuid 单源；非 16 位 hex = 坏串归运行时红字不重复裁决） |
| 测试（T8） | TilemapTests +15 断言（派生查询/resolve 分级六族/多 chunk ceil）；GameplayTests 钳制七例（滑墙/撞停/图外/无图旁路/未解析旁路/墙内微步与跨格/击退同钳）；RendererTests chunk 族（≤4 预算/两帧收敛/垫底包序/quad 几何/epoch 重烘/换图释放/悬空瓦跳） |
| script-tests（T9） | TestTilemapChannel 双 Phase：C# 探针（typeId 34 表尾）读全 API → RtUi 槽精确串 `T 4x4c32 t10-1 wTFF c20 p8016` / 无图 `F 0x0c0 t-1-1-1 wTTT c-1-1 p-1-1`；behaviours 精确名单断言 34→35 |
| smoke（T10） | `--smoke-tilemap`（EditorAppSmokeTilemap.cpp 新 TU，五挂点）：**空目录程序化自播种**夹具项目（project.lemon + stbi_write_png 2×32×32 PNG + ground.tileset + Map.scene 40×24/cell32，RLE 走引擎 codec 单源）→ f60 Edit gameRT 捕获 → f70 EnterPlay → f100 Play gameRT 捕获**逐位同** + 地/墙/标记三像素（标记 = 墙精灵红色调压地形——垫底与上层一次证明）→ f120 StopPlay → f140 复原捕获逐位同。质量档钉 Low（fxChain 关）；通用 editor-smoke 断言面豁免（smokeTilemap = 夹具场景/项目整体替换，裁决归 SmokeTilemapVerdict）；回归 full 29→**30** 步 |

## 2. 实现期发现并修复的既有缺陷（D-②k）

**Renderable 槽匹配漏比 orderTier**（`Renderable.cpp:158-163`，M8 批⑤ 引入 tier 排序时漏比）：槽匹配只比 blend/filter/layer/atlas——同页跨档内容被并入**首成员档位**，`orderTier` 垫底契约对首批创建者档位以外内容失效。批② 地形 tier 8 与实体 tier 16 同页（运行时 LAT1 全页打包）→ 地形并入 16 档 → 垫底断言首跑实红暴露。
修复 = 匹配加 `key.orderTier == OrderTierOf(order)`（与排序契约 `layer → orderTier → hash`、MakeBatchKey 哈希面 tier 已入 hash 对齐）。**既有内容逐位不变实证**：同档内容槽归属不变；跨档拆分后桶序与档内 sortKey 序同向——金回放三档 mismatches=0 + 回归实跑全绿。

## 3. 门禁实测（2026-11-09）

- **构建**：零错误零新增警告（全目标；既有 GameUI.cs CS8604/EcsTests 未用变量为存量告警）。
- **ctest**：4/4。
- **engine-tests**：**35,682**（+61；绊线 35,600→**35,650** 随批上调）。
- **script-tests**：**2,069**（+5；Lemon.Tilemap 三槽探针双 Phase）。
- **vtable**：63（ScriptHost.h 双侧同步 + register2 min 拷贝；端到端探针抓漂移）。
- **金回放三档**：sim-st `mismatches=0`（avg 6.329ms）/ sim-mt `mismatches=0`（avg 2.308ms）/ script `PASS (mismatches=0)`——**零重录**（D-②h 结构保证：无图旁路 + 提取空态零工作 + vtable 尾加）。
- **smoke-tilemap**：`夹具装载OK / Edit-vs-Play 逐位同 / 地OK 墙OK 标记OK / ExitPlay 复原逐位同 => PASS`（单独复跑 + 回归步）。
- **packager 直证**（正/阴两例）：td-author-path 临时夹具 + pkgcheck.tileset（sprite 引用 tower.png）+ Tower.scene tilemap 段 → `pkg-selfcheck OK`（files=256 / closureMiss=0）；阳例 16 位 hex 有效引用零误报；阴例① .scene `tilemap.tileset` 悬空 → `引用悬空：Scenes/Tower.scene 字段 'tilemap.tileset' 值 7e58a000000000ff 不在资产索引`；阴例② .tileset `tiles[].sprite` 悬空 → 同名红字命中。
- **回归 full**：**PASS=30 FAIL=0**（exit 0）。两次终跑：run1 = 29/30（唯一红 = smoke-tilemap 在回归内被通用 editor-smoke 断言面拦下——entities 守恒/assets 固定 guid/overlay 网格像素阈值按 demo 夹具标定，不适用整体替换夹具；修 `!launch.smokeTilemap` 豁免后 run2 = **30/30**）。bench-survivor run1 68 / run2 77（≥65 门禁，2026-11-08 重锚口径）。
- **README 纪律核对**：`.tileset` 解析产物成为引擎层依赖（Assets→ECS 方向，PlayCaches 包含 TilesetAsset）——无新第三方依赖，THIRD_PARTY/07 移植矩阵零变动（红线未触发）。

## 4. 过程事件

- 首跑 smoke 三红→绿链：① 夹具播种顺序（SeedSmokeProject 先占 project.lemon → 无 Map.scene）——seed 前置 + smoke 分支豁免；② 标记像素断言未做世界→RT 换算（HiDPI 2616×1472 vs 世界 1280×720）——改用 `Viewport().WorldToScreen`（smoke-light 同款）；③ 回归内 smoke-tilemap 红 = 通用 editor-smoke 断言面（entities 守恒/assets 固定 guid/overlay 网格像素）不适用整体替换夹具 → `!launch.smokeTilemap` 豁免（裁决单源）。
- 测试抓真缺陷：RendererTests 垫底断言首跑红 → 定位 Renderable 槽匹配漏 tier（D-②k）；GameplayTests 滑墙期望值首跑红 = 断言算错（x 会持续推进到墙前 62 再滑动）——修正期望非改实现。
- 夹具口径执行期调整（批文件 r1）：程序化自播种替代检查入库夹具目录（二进制零入库、smoke-audio 同纪律）。
