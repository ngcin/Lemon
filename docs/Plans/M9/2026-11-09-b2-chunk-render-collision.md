# 批② —— Tilemap chunk 烘焙渲染（路径 A）+ 碰撞网格钳制

Status: done ✅（2026-11-09 机器面收批——T1–T11 全勾销；门禁见 §5/§8；实现详情 [DevLog](../../DevLog/2026-11-09-m9-b2-chunk-render-collision.md)；已提交：feat 代码 + docs 文档两提交，bench 重锚遗留改动独立面未混入）

> 主题：M9 关键链第二环——批① 落库的网格数据变成画面与碰撞。设计权威 = [ADR-021 D1/D3/D5/S3/S4](../../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md)；枢纽页 [M9.md](./M9.md) 批② 行。出口判据：夹具 .scene（含 tilemap 段）编辑器装载截图 vs Play 截图同画面（同一提取路径的机器证明，不依赖笔刷 UI——交互摆图在 ④，r1 评审轮改口径）；脏 chunk ≤4/帧重建；walkable 派生 + Movement 钳制滑墙单测；bench-mow/survivor 门禁不降。
> 承接批① 登记遗留：tileset guid→spriteId 解析 + 值域第二级校验（D-①b）；packager CheckDanglingRefs hex 引用形覆盖；SDK Lemon.Tilemap 门面（批① 注"随②/④"）。
> 基线（2026-11-08 批 Q1 后）：回归 full 29 步 / engine-tests 35,621（绊线 35,600）/ script-tests 2,064 / vtable 60 / ctest 4/4 / 金回放三档 m8b5+m8b1。

> **修订块**
> - **r1（2026-11-09 实现期实报）**：① **T10 夹具口径调整**——原规划"检查入库夹具目录"改为**空目录程序化自播种**（SeedSmokeTilemapProject：project.lemon + stbi_write_png 程序化 2×PNG + .tileset + Map.scene，RLE 走引擎 codec 单源）——与 smoke-audio 同纪律、二进制零入库（D10 程序化 hermetic 精神）；回归步 = `--project ${TMP}/tilemap --smoke-tilemap`。② **实现期发现并修复 Renderable 槽匹配缺 orderTier 比较**（详见 D-②k）——批② 垫底断言首跑即红暴露的既有缺陷（M8 批⑤ 引入 tier 时漏比）。③ 锚定：`Scene` 增 `TilemapGen()` 换代计数（Set/Clear 单调 +1）——提取侧绑定 = 指针+代数双键，防 unique_ptr 释放后同址复用被误判"同图" stale 缓存（原设计仅指针比较，实现期识别为真实风险）。


## 1. T0 前置核对（2026-11-09 完成，证据行号）

| # | 核对项 | 结果 |
|---|---|---|
| 1 | 提取路径单源 | `SceneExtractor::Extract`（SceneExtractor.cpp:16）= 编辑器 ViewportRenderer 每渲染帧直调（ViewportRenderer.cpp:459-461）与 lemon-game RenderExtractSystem（SceneExtractor.cpp:180-184）共用——tilemap 通道加在此处 = 两壳自动同路径，零第二实现 |
| 2 | 排序垫底机制 | 槽比较器 layer→orderTier→hash（Renderable.cpp:246-248）；OrderTierOf(order)=order>>12+16（Renderable.h:43）；现网背景 Ground sortOrder=-100/tier 15（Grass/Night.scene 实测），实体 order≥0/tier 16——terrain 取 order=-32768 → tier 8 = int16 域最低档，恒垫底 |
| 3 | quad 锚定/尺寸 | 单位四边形 [-0.5,0.5] 中心锚定（sprite.vert aCorner）；Extract 乘 sprite 像素尺寸（Renderable.cpp:204-205 scale×widthPx）；pivot 字段声明未消费（Atlas.h:39 全库唯一命中）——瓦 quad pos=格中心、scale=cell/ nativePx |
| 4 | 相机 Y 向 | Camera2D.h:21 Y 向下直映射——格 (x,y) 世界矩形 [x·cell,(x+1)·cell]×[y·cell,(y+1)·cell]，行 0=顶 |
| 5 | Movement 挂点 | Systems.cpp:774-804：Velocity 池 ParallelFor 积分 `tf->pos += v*dt` + World bounds 钳制；无 Mover 组件（03 表注 Velocity/Mover/Knockback 中 Mover 未实现）——钳制加在积分处，无 tilemap 时每 tick 一次 null 判、每实体零成本 |
| 6 | 解析源先例 | `PlayCacheSource`（PlayCaches.h:25：Each(type)/FindSprite/HasClip）双适配器已在场：DbPlayCacheSource（EditorContext.cpp:600，scratch 单槽）/ IdxPlayCacheSource（GameEntry.cpp:338）——ResolveTilemap 复用此接口，零新适配器；ReadFileText 本地 helper（PlayCaches.cpp:22）同 TU 复用 |
| 7 | 编辑器接线点 | OpenScene（EditorContext.cpp:92 ResolveSpriteRefs 后）/ EnterPlay（:836 Load 后、:879 ResolvePlayScripts 前——Awake 可查）/ ExitPlay（:918 后）/ OpenSceneRecovery（:237 后）/ 结构 Undo（:1019 后）；Play 内换场 afterBuild（EditorAppScripts.cpp:295-305）。EnterPlay/ExitPlay 均 Save→Load 快照重建（:830/:909）——派生缓存不入档，必须重解析 |
| 8 | 运行时接线点 | GameEntry 初装（:803 ResolveSpriteRefs 后）+ afterBuild（:983-991 同序列）；IdxPlayCacheSource 已在 :921 使用 |
| 9 | vtable 尾槽 | 尾 = animEventIdByName（ScriptHost.h:208 / ScriptHost.cpp:698 / NativeApi.cs:85）；register2 min 拷贝+尾零（NativeApi.cs:115-121）；无槽数 static_assert——两侧同步改 struct+聚合初始化，端到端测试抓漂移 |
| 10 | SDK 门面先例 | Table.cs 静态查询门面 + Native 判空降级（NativeApi.cs:377-403）；SDK 零 Vector2——float x/y 对惯例；WorldToCell/CellToWorld 可纯 C# sugar（网格原点 (0,0) 固定）零槽位 |
| 11 | packager 敞口 | CheckDanglingRefs（Tools/packager/main.cpp:262-272）只扫五扩展名 + "guid" 子串键 u64 值——tilemap.tileset / tiles[].sprite 的 16 位 hex 串形不在覆盖面（批① T0-6 登记）；目录全拷无白名单（:245-258）→ .tileset 入包天然（批① T5v 已证） |
| 12 | 测试基建 | AtlasRegistry 无设备可测（RendererTests.cpp:122 假 Texture 句柄）；Movement 测试先例 GameplayTests.cpp:1894；script-tests = main.cpp 硬编码名单 + TestScript.cs Configure 表尾注册 + RtUi 槽断言（Q1 钉板 :2011-2025 先例）；引擎 checks 绊线 TestMain 35,600 随批上调 |
| 13 | 编辑器 smoke 五挂点 | Seed/Frame/Capture/Sample/Verdict（EditorApp.h:356-360）+ EditorEntry 旗标 + AnySmokeMode（EditorApp.h:104）+ frames≥240 守卫（EditorApp.cpp:471）+ CMake TU（Editor/CMakeLists.txt:64-69）；gameRT 读回 = DebugRecordTextureCapture 下帧 fetch（EditorAppSmokeLight.cpp:183-199）；两视口同 ActiveScene（ViewportRenderer.cpp:476-478），gameRT 无 overlay——Edit/Play 同相机同内容逐位同可判 |
| 14 | StateHash 面 | 批① T4 显式字段哈希（w/h/cell/guid/tiles 原始字节）——TilemapData 追加派生字段不动哈希；无 tilemap 场景零贡献（空态零字节） |
| 15 | 批键槽匹配（实现期发现） | `Renderable.cpp:158-163` 槽匹配漏比 orderTier（M8 批⑤ 引入 tier 时）——同页跨档内容并入首成员档位，"tier 垫底"契约失效；批② 首跑垫底断言实红 → T4 随修（D-②k） |

## 2. 文件级分解

| # | 文件 | 动作 | 估行 |
|---|---|---|---|
| T1 ✅ | `Engine/ECS/Tilemap.h` | 派生缓存追加（S3 目标形）：`resolved`/`tileSpriteIds`/`walkable`/`chunksX,chunksY`/`chunkEpoch`/`resolveEpoch` + `kTilemapChunk=16` + 内联查询 `TileAt/WalkableAt/WalkableWorld/CellCenter` | ~80 |
| T2 ✅ | `Engine/Assets/PlayCaches.h/.cpp` | `TilemapResolveStats` + `ResolveTilemap(Scene&, const PlayCacheSource&)`（Each(Tileset) 寻 guid → 解析 → 值域二级校验 → tileSpriteIds/walkable/chunkEpoch 填充；D-②b 分级红字） | ~130 |
| T3 ✅ | `Engine/Systems/Systems.cpp` | MovementSystem 地形钳制（轴分离滑墙；无图/未解析旁路零成本） | ~25 |
| T4 ✅ | `Engine/Renderer/SceneExtractor.h/.cpp` + `Renderable.cpp`（D-②k 修复） | tilemap chunk 通道（消费侧 TileChunk + 指针+Scene::TilemapGen 双键 + ≤4/帧 + LastChunkRebuilds 探针 + 越域防御）；Renderable 槽匹配补 orderTier | ~130 |
| T5 ✅ | 接线七点：`EditorContext.h/.cpp`（ResolveTilemap 薄壳 + 五调用点）、`EditorAppScripts.cpp` afterBuild、`GameEntry.cpp` 初装+afterBuild | 每点 = ResolveSpriteRefs 后一行调用（EnterPlay 先于 ResolvePlayScripts） | ~45 |
| T6 ✅ | SDK 三槽（vtable 60→63）：`ScriptHost.h/.cpp` + `NativeApi.cs` + `Tilemap.cs`（新门面） | 查询合并批量口；WorldToCell/CellToWorld 纯 C# sugar | ~120 |
| T7 ✅ | `Tools/packager/main.cpp` | CheckDanglingRefs 扩 .scene tilemap.tileset + .tileset tiles[].sprite（HexToGuid 单源；正/阴两例实跑直证） | ~40 |
| T8 ✅ | `tests/engine/TilemapTests.cpp` + `GameplayTests.cpp` + `RendererTests.cpp` | 派生查询/resolve 分级/钳制滑墙七例/chunk 预算垫底几何释放 | ~260 |
| T9 ✅ | `tests/script/main.cpp` + `TestScript.cs`（typeId 34） | TestTilemapChannel 双 Phase（有图全 API / 无图降级）RtUi 槽精确断言 | ~120 |
| T10 ✅ | `EditorAppSmokeTilemap.cpp`（新 TU）+ 五挂点接线 + `tools/editor-regression.sh` 新步 | `--smoke-tilemap`：程序化自播种夹具 → Edit vs Play gameRT 逐位同 + 地/墙/标记三像素 + ExitPlay 复原逐位同（full 29→30） | ~280 |
| T11 ✅ | 门禁跑 + 收批落账 | §5/§8 全量实测 + 批文件勾销 + [DevLog](../../DevLog/2026-11-09-m9-b2-chunk-render-collision.md) + WIP/AGENTS 基线行/M9.md/08 同步 | 0 |

> 估 ~1.3k 行（含测试/夹具）≤2k 上限。超限拆批预案：②a（T1–T5 引擎+接线）/②b（T6–T10 SDK+packager+smoke）。

## 3. 实现级语义定案（ADR 框架内，本文件冻结）

- **D-②a 全覆盖单层模型**：每格必有瓦（批① RLE 值域 [0, tiles数) 已冻结，无空哨兵）；"空地"= tileset 内透明精灵瓦。渲染跳过 `IsValidSprite=false` 的瓦（悬空/未注册），碰撞仍依 solid 标志——渲染与碰撞解耦。
- **D-②b 解析失败分级**：tileset 查无/读不出/ParseTilesetJson 拒/场景 tiles 值域越界 → `resolved=false`（无渲染无钳制）+ 红字聚合计数（ADR S2"越界拒载"在解析期兑现——档装载不依赖 tileset 解析，批① D-①b 两级校验的第二级）；个别瓦 sprite 悬空 → `resolved=true` + 该瓦不渲染 + danglingSprites 计数红字（SpriteRefs"悬空不静默清零"同款）。
- **D-②c 排序垫底**：terrain renderable = sortingLayer 0 + sortOrder -32768（orderTier 8 = int16 域最低档）。ADR"专属 sortingLayer"落实为 **tier 8 独占最低档**——现网无其他 tier 8 内容（Ground -100/tier 15，实体 ≥0/tier 16）；跨纹理页同键合批，orderTier 保证整批垫底（M8 批⑤ 先例）。
- **D-②d chunk 缓存分工**：TilemapData 持**内容侧** `chunkEpoch`（resolve 全置 ++resolveEpoch；④ 编辑落笔 bump 单 chunk——本批无编辑面，resolve 是唯一写点）；SceneExtractor 持**消费侧**每 chunk bakedEpoch + rids（多消费者各自独立跟踪；场景戳变/tilemap 指针变 → 全释放重建）。脏判定 = 两侧 epoch 不等；重建 ≤4/帧、chunk 下标序（确定性）；40×24=6 chunk → 2 帧铺满，smoke 捕获帧远在预算收敛后。
- **D-②e 钳制语义**：resolved tilemap 在场 → **全 Velocity 实体**轴分离滑墙（X 先 Y 后固定序；目标格不可走则弃该轴位移 = 沿墙滑动）；**点语义无半径**；**图外格 = 阻挡**（tilemap 定义可玩域）；无图/未解析 = 整体旁路（每 tick 一次 null 判，每实体零成本——金回放零漂移结构保证）。困在墙内可走出（只判目标格）。高速隧穿（单帧位移 > cell）不防——登记触发项（TD 怪速 ≪ cell/帧；扫掠钳制触发再立）。
- **D-②f cell 口径**：场景 `cell` = 网格节距权威；tileset cellW/H = 素材尺寸提示不约束（不校验相等）；瓦 quad = cell×cell 世界像素（scale = cell/spriteNativePx），中心锚定 ((x+0.5)·cell, (y+0.5)·cell)；Y 向下行 0=顶（Camera2D 约定）。
- **D-②g SDK 三槽**（查询合并批量口，ADR S4"防槽位膨胀"）：`tilemapInfo(w*,h*,cell*)→1/0`（**resolved 才算有图**）；`tilemapGetTile(x,y)→int32`（-1=无图/越界）；`tilemapIsWalkable(x,y)→1/0`（无图/未解析=1 真空可走 = 引擎钳制旁路口径；图外=0 阻挡）。WorldToCell/CellToWorld = C# 纯 sugar（floor 换算/格中心），无图返回 (-1,-1) 哨兵；SDK float x/y 对惯例（零 Vector2 先例）。vtable 60→63（ADR-018 线 72 余量 9）。
- **D-②h StateHash 零改动**：派生字段不入哈希（批① 哈希面 = 显式五字段，不随结构追加漂移）；Movement 旁路 + 提取空态零工作 + vtable 尾加旧 SDK min 拷贝 = 金回放零重录三重结构保证，任一实证红 = 设计漂移红旗停工查因。
- **D-②i packager hex 形覆盖**：.scene 查 `tilemap.tileset`、.tileset 查 `tiles[].sprite`（按扩展名定点，不进深遍历防误伤）；16 位 hex 串 → `assets::HexToGuid` 单源（Q1 收口）→ 对索引查无 = 悬空红字（u64 形同口径）。"tileset dependencies[] 提取"兑现 = 解析期 sprite guid 清单即依赖面（manifest dependencies[] 机制全库未实现，不落新机制——hex 悬空扫描即覆盖；登记不扩）。
- **D-②j smoke 口径**：夹具项目钉 Low 质量档（fxChain 关 = 最简渲染路径，两捕获同链）；gameRT（无视口 overlay）Edit 装载态 vs EnterPlay 后 Play 态**逐位同**（静态夹具：无脚本无 Velocity 无灯）；ExitPlay 后再捕获与 Edit 基线逐位同（恢复链重解析证）。lemon-game 端到端不在本批——⑦ smoke-td 载体（GameEntry 两接线点 = ResolveSpriteRefs 三行先例同构）。
- **D-②k 批键槽匹配补 orderTier（实现期修复，既有缺陷）**：`RenderableManager::Extract` 槽匹配原只比 blend/filter/layer/atlas——同页跨档内容被并入**首成员档位**（M8 批⑤ 引入 tier 排序时漏比），"orderTier 垫底"契约对首批创建者档位以外的内容失效（批② 地形 tier 8 与实体 tier 16 同页即被吞，垫底断言首跑实红）。修复 = 匹配加 `key.orderTier == OrderTierOf(order)`，与排序契约（`layer → orderTier → hash`）和 MakeBatchKey 哈希面（tier 已入 hash）对齐。**既有内容逐位不变**：同档内容槽归属不变；跨档拆分后桶序与档内 sortKey 序同向（金回放三档 mismatches=0 + 回归实跑实证）。

## 4. 测试计划

- **TilemapTests 增量**：walkable 派生（solid 真值表）；解析分级（tileset 查无/坏 JSON/值域越界 → resolved=false；sprite 悬空 → resolved=true+计数）；chunkEpoch 全置/重解析递增；CellAt/WalkableWorld 边界（负坐标/图外/行主序）；CellCenter 锚定。
- **GameplayTests 钳制族**：撞墙停（拒轴位移弃）/斜向滑墙（45° 向墙沿墙滑）/图外阻挡/无图旁路逐位同旧/unresolved 旁路/墙内可走出/Knockback 叠加同钳制。
- **RendererTests chunk 族**：首 Extract 重建 ≤4 且 >0（LastChunkRebuilds 探针）；ceil(nch/4) 帧铺满（alive==瓦数）；铺满后零重建；换 tilemap 指针旧 rids 全释放；场景戳变全释放；terrain 包 layer 0/tier 8 且排序先于 order 0 实体包（垫底钉板）；悬空瓦不建 renderable。
- **script-tests**：TestTilemapChannel——C# 探针读 Width/Height/CellSize/GetTile（含越界 -1）/IsWalkable（墙 0/地 1/图外 0）/WorldToCell/CellToWorld 往返 + 无图场景降级（Info=false/GetTile=-1/IsWalkable=true）→ RtUi 槽精确串断言；修前 X1→修后全绿自证（Q1 先例）。
- **smoke-tilemap（回归新步，full 29→30）**：夹具 .scene 真装载（OpenScene 全链：archive→ResolveSpriteRefs→ResolveTilemap）；Edit gameRT 捕获 → EnterPlay → Play gameRT 捕获逐位同 + 地面格/墙格/标记精灵三像素断言（墙色≠地色、标记压地形）→ ExitPlay → 复原捕获与基线逐位同；--validate（Vulkan 改动纪律）。
- **金回放**：三档 mismatches=0 零重录实证（D-②h 结构保证）。
- **packager 直证**：td-author-path 临时夹具 + tilemap 夹具件真实出包 selfcheck OK（批① T5v 先例）；阴性 = 临时改坏 tileset guid → 悬空红字（一次性 DevLog 登记）。

## 5. 出口判据（机器面，M9.md 批② 行映射）

- [x] 夹具 .scene 编辑器装载截图 vs Play 截图同画面（smoke-tilemap 逐位同 + 三像素断言；进回归链 full 30 步——回归内实跑 PASS）
- [x] 脏 chunk ≤4/帧重建（RendererTests LastChunkRebuilds 探针：首帧恰 4/次帧余 2/第三帧 0）+ 地形 tier 8 垫底钉板（含 D-②k 槽匹配修复）
- [x] walkable 派生 + Movement 钳制滑墙单测全绿；解析二级校验（值域越界拒）钉板
- [x] SDK Lemon.Tilemap 三槽 + script-tests 钉板（2,069）；vtable 63 双侧同步
- [x] 门禁（§8 实测）：构建零新增警告 / ctest 4/4 / engine-tests 35,682（+61，绊线 35,600→35,650）/ script-tests 2,069（+5）/ 金回放三档 mismatches=0 / 回归 full **30/30** / bench-survivor 77 ≥ 65

## 6. 不在本批（防蔓延）

自动瓦片 47 变体（③）；笔刷/TilePalette/Undo/编辑落笔（④——chunkEpoch 单 chunk bump 接口预留不消费）；NavField/FlowFollower/NavigationSystem（⑤）；A*/NavBlocker（⑥）；lemon-game tilemap 端到端 smoke（⑦ 载体）；tileset 热重导 live 重解析（④ 候选登记）；高速扫掠钳制（触发登记）；manifest dependencies[] 新机制（D-②i 登记不扩）；运行时改图 API（ADR Non-goals）。

## 7. 已知坑/风险

- **派生缓存不入档**：EnterPlay/ExitPlay/结构 Undo/Recovery 都是 Save→Load 快照重建——漏任一接线点 = 该路径 tilemap 静默失效（resolved=false）。五+二接线点逐一核对（T0-7/8），smoke 的 ExitPlay 复原比对是机器防线。
- **DbPlayCacheSource 定义在 EditorContext.cpp:600**（OpenScene :73 之后）——ResolveTilemap 薄壳须定义在 :637 后（ResolveSpriteRefs 薄壳 :1041 同款位置），调用点经头文件声明。
- **scratch 单槽**：DbPlayCacheSource::FindSprite 返回 scratch 引用——逐瓦拷贝 spriteId 后才可下次调用。
- **chunk 重建预算 vs 首载铺满延迟**：1024×1024 极端图 = 4096 chunk → 1024 帧铺满（防尖峰取舍，ADR D1 口径）；TD 40×24 = 2 帧。smoke 捕获帧 ≥f100 远在收敛后。
- **回归期严禁并行 bench/金回放**（自造 GPU 争用，M8.5 批⑭）；smoke-tilemap 像素逐位同若遇质量 EMA 降档 = 已钉 Low 规避（D-②j）。
- **工作树既有未提交件**：bench 重锚四文件（AGENTS/WIP/08/editor-regression.sh，2026-11-08 用户拍板已落改未提交）+ svr-test anim 夹具 untracked + .workbuddy-ai/——本批不动它们；提交期分面处理（禁混合携带）。
- **guid-lint**：夹具 .meta/.tileset/.scene 的 hex guid 是数据非代码（td-author-path 先例在册）；C# 侧 WorldToCell sugar 无手填 guid。

## 8. T11 门禁实测（2026-11-09）

- **构建**：零错误零新增警告（全目标）。
- **ctest**：4/4。
- **engine-tests**：**35,682**（+61：派生查询 13/resolve 分级 24/钳制七例 14/chunk 渲染族 10 左右分布；绊线 35,600→**35,650** 随批上调，`TestMain.cpp` kChecksFloor）。
- **script-tests**：**2,069**（+5：有图全 API/无图降级/探针完成/导出解析；behaviours 名单 34→35 两处精确断言随批 +1）。
- **vtable**：60→**63**（尾追 tilemap 三槽；register2 min 拷贝 + 端到端探针抓漂移）。
- **金回放三档**：sim-st `mismatches=0`（avg 6.329ms）/ sim-mt `mismatches=0`（avg 2.308ms）/ script `PASS (mismatches=0)`——零重录。
- **smoke-tilemap**：`夹具装载OK / Edit-vs-Play 逐位同 / 地OK 墙OK 标记OK / ExitPlay 复原逐位同 => PASS`（回归内实跑 + 单步复跑）。
- **回归 full**：**PASS=30 FAIL=0**（exit 0；两次终跑：run1 = 29/30 唯一红 = smoke-tilemap 通用断言面未豁免 → 修后 run2 = **30/30**；bench-survivor run1 68 / run2 77，均 ≥ 65）。
- **packager 直证**（一次性，不入回归——⑦ smoke-td 承接端到端）：阳例 td-author-path + pkgcheck.tileset + Tower.scene tilemap 段 → `pkg-selfcheck OK`（files=256 / closureMiss=0 / essentialMiss=0）；阴例① .scene `tilemap.tileset` 悬空 / 阴例② .tileset `tiles[].sprite` 悬空 → 双双 `引用悬空：… 不在资产索引` 红字命中。