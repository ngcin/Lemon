# 批① —— Tilemap 数据面：RLE codec + .tileset 资产 + tilemap 段 + StateHash 零漂移

Status: done ✅（2026-11-08 机器面收批——T0–T6 全勾销；门禁见 §5/§8；提交链 `7563af5` T1 / `a0f5e49` T2 / `4b03204` T3 / `7a685e1` T4 / `b94dd18` T5 / T6 收批提交；[收官 DevLog](../../DevLog/2026-11-08-m9-b1-tilemap-data.md)）

> 主题：M9 关键链第一环——网格数据住下来、存进档、哈希零漂移。设计权威 = [ADR-021 S1–S4/D3/D5](../../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md)；枢纽页 [M9.md](./M9.md) 批① 行。出口判据：无 tilemap 旧档逐位不变（金回放零重录实证）+ RLE 往返/坏数据拒载 + .tileset 解析校验 + StateHash 空态零字节钉板。
> 本批 **SDK 零改动**（Lemon.Tilemap 门面随②/④）→ script-tests 2,063 逐位不变 / vtable 60 不变。

## 1. T0 前置核对（2026-11-08 完成，证据行号）

| # | 核对项 | 结果 |
|---|---|---|
| 1 | **.meta type 序列化形态**（ADR-012 后果条首要核对项） | **字符串名**（`AssetDatabase.cpp:372/1062/1098/1219` = `AssetTypeName`）→ AssetType::Tileset 插 Generic 前零 .meta/manifest 漂移，"数值尾加保序"顾虑不成立 |
| 2 | StateHash 插入点 | `StateHash.cpp:70-81` ComputeStateHash 只哈希 ComponentRegistry 循环——循环后追加 tilemap 贡献，空态零字节 = 零重录结构性保证 |
| 3 | SceneArchive 四装载路径 | Load(:544 清+建)/BuildInto(:554 追加)/ValidateParse(:563 预检同链)/StagedSceneBuild::Parse(:625)+SceneSwitcher 集成(:361-364 档名恢复点 = tilemap 集成同构插入位)；Save(:352) 仅有网格才写段 |
| 4 | Scene 级落位先例 | `Scene.h:23/145` SpatialHash = 前置声明 + unique_ptr + .cpp 析构——TilemapData 同款（Scene.h 不引完整类型） |
| 5 | 测试注册 | `tests/CMakeLists.txt:6-16` 显式 TU 列表 → 新 TU `tests/engine/TilemapTests.cpp` 加行；checks 绊线 35,000（TestMain）随批上调 |
| 6 | packager 拷贝面 | **目录全拷无扩展名白名单**（`Tools/packager/main.cpp:245-258`）→ .tileset 入包天然（T5 验证项，预期零代码）；**CheckDanglingRefs(:262-272) 只扫五扩展名 + u64 Guid 后缀键——tilemap/tileset 的 hex 引用形不在覆盖面 → 敞口登记②/⑨，非本批** |
| 7 | RLE 值域校验依赖 | 档装载不依赖 tileset 解析（运行时/编辑器解耦）→ 校验分两级（§3 D-①b） |

## 2. 文件级分解

| # | 文件 | 动作 | 估行 |
|---|---|---|---|
| T1 | `Engine/Serialization/TilemapCodec.h/.cpp`（新） | RLE 单源：`Encode(tiles)→string`；`Decode(text, expectedLen, maxVal, out)→bool`。格式 = 十进制 `次数x值;`（单例省 `1x`，ADR-021 S2）；拒载面 = 非法字符/负数/u32 溢出/展开长度 ≠ expectedLen/值 > maxVal/空串。头文件无 Json/无 STL 容器泄漏（纯 span 面） | ~120 |
| T1t | `tests/engine/TilemapTests.cpp`（新 TU）+ `tests/CMakeLists.txt` | RLE 黄金向量（冻结期望串）+ 往返不动点 + 坏数据族 + maxVal 拒；CMake 加行 | ~150 |
| T2 | `Engine/ECS/Tilemap.h`（新） | `TilemapData{u32 w,h,cell; u64 tilesetGuid; vector<u32> tiles;}`（网格核；walkable/chunk/NavField 随②/⑤ 按 S3 目标形追加，本批不预置）+ 维度钳常量（§3 D-①f） | ~50 |
| T2s | `Engine/ECS/Scene.h/.cpp` | 前置声明 + `unique_ptr<TilemapData> tilemap_`（SpatialHash 同款）+ `Tilemap()/HasTilemap()/SetTilemap()/ClearTilemap()` | ~30 |
| T3 | `Engine/Serialization/SceneArchive.cpp` | Save 尾追加段（仅有网格写键）；ParseSceneDoc 段形状校验（字段齐全/类型/维度钳/RLE 结构解码，失败响亮拒 = ValidateParse 预检同链）；`ApplySceneTilemap`（Load/BuildInto 共用，替换语义 §3 D-①a）；StagedSceneBuild::Impl 持 `tilemap+hasTilemap`（Parse 段解码，独立于 doc——ReleaseDocChunk 后存活，L25 先例）+ `HasTilemap()/Tilemap()` 访问器 | ~120 |
| T3s | `Engine/ECS/SceneSwitcher.cpp` | 集成点 :364 档名恢复同构位：staged 有 tilemap → SetTilemap，无 → ClearTilemap（激活帧原子，预备帧主世界不动） | ~10 |
| T4 | `Engine/ECS/StateHash.cpp` | 组件循环后：`if HasTilemap → U64(w),U64(h),U64(cell),U64(guid),Bytes(tiles 原始字节)`（raw-memory 惯例同字段哈希；序固定；空态零字节） | ~15 |
| T4t | TilemapTests.cpp | 哈希钉板：无 tilemap 零漂移/有则分歧/移除复原/同网格异 RLE 编码等哈希 | ~60 |
| T5 | `Engine/Assets/TilesetAsset.h/.cpp`（新） | `TilesetDef`  plain struct（cell/tiles[{spriteGuid,solid,group}]/autotileGroup/maskToTile[256]）+ `ParseTilesetJson`（nlohmann 红线留 .cpp，AnimAsset/TableAsset 先例）。校验：schemaVersion ≤1 / cell>0 / tiles ≤4096 / sprite guid 恰 16 位 hex（HexToGuid 单源）/ autotile 可缺（纯 group 0 合法）/ 在场则 maskToTile 恰 256 项值域 < tiles 数 | ~180 |
| T5a | `Engine/Assets/AssetTypes.h/.cpp` | enum Tileset 插 Generic 前 + name "tileset" + TypeOf(".tileset")（T0-1 已核对字符串序列化） | ~6 |
| T5t | `tests/engine/AssetsTests.cpp` | tileset 解析阴/阳 + TypeOf/name 往返 + .meta type 串（DB 级先例） | ~120 |
| T5v | packager 验证 | .tileset 入包直证（目录全拷预期零代码；跑一次 pkg 检包内文件） | 0 |
| T6 | 门禁跑 | §5 全量 | 0 |

> 估 ~1.2k 行（含测试）≤2k 上限。超限拆批预案：①a（T1–T3 codec+数据+档案）/①b（T4–T5 哈希+资产）。

## 3. 实现级语义定案（ADR 框架内，本文件冻结）

- **D-①a 替换语义（刻意不对称，勿"统一"）**：Load/换场激活帧对 tilemap = **全量替换**（新档无段 = ClearTilemap）；与 name 的"档含才覆写"**不同**——name 是显示元数据有调用方默认名兜底，tilemap 是世界状态、场景档是其完整定义（旧图残留 = 穿帮）。BuildInto 暂存期只写 staging Scene（预备帧主世界逐位不动，ADR-017 D3）。
- **D-①b RLE 校验分级**：本批 = 结构校验（长度 == w×h / u32 值域 / 坏串拒载；codec maxVal 参数单测钉板）；**值域 < tileset.tiles 数 = 解析期校验随②**（档装载不依赖 tileset 解析）。ADR S2"值域越界拒载"经 ①+② 两级兑现，形状不变。
- **D-①c 形状分期**：TilemapData 本批 = 网格核五字段；walkable/chunk 缓存（②）/NavField（⑤）按 S3 目标形追加，不预置空字段。
- **D-①d 哈希面 = 展开 tiles 原始字节**（非 RLE 串——同网格异编码必须同哈希，状态基而非序列化基）；字段序 w,h,cell,guid,tiles 固定。
- **D-①e AssetType 插位 = Generic 前**（字符串序列化已核对；Generic 保持兜底尾）。
- **D-①f 维度钳**：w,h ∈ [1,1024]，cell ∈ [1,256]（分配炸弹防线；TD 40×24 / ARPG 百格级余量充足）——越界拒载红字。ADR"导入校验"授权框内的实现细节，本文件登记。

## 4. 测试计划（TilemapTests 新 TU + AssetsTests 增量）

- **RLE**：黄金向量（`{0,0,0,1,2}` → `3x0;1;2` 形态冻结）/往返不动点/全同长游程/交替/单例省写/坏串族（非法字符/负数/溢出/长度 mismatch/空串/尾分隔符）/maxVal 拒。
- **tilemap 段**：Save→Load→Save 逐字节不动点；无网格档 Save 输出**无 tilemap 键**（与改动前基线夹具逐字节比对）；Load 清旧图；BuildInto 替换语义阴/阳（有→无清）；坏段（缺字段/类型错/RLE 长度 mismatch/维度越钳）拒载 + 告警捕获（SetLogSink 先例）。
- **StateHash**：无 tilemap 与基线等哈希；置入分歧；移除复原；同网格异 RLE 等哈希。
- **Staged**：Parse 携带 tilemap；ReleaseDocChunk 后访问器存活（L25 阴例）；异步/同步孪生哈希全等 + tilemap 等值（TestSceneAsyncReplayFrameContract 同构扩展）。
- **tileset**：合法解析逐字段；tiles 超 4096 拒/maskToTile 非 256 拒/值域越界拒/guid 非 16 位 hex 拒/cell≤0 拒/schemaVersion>1 拒/autotile 缺省合法；TypeOf(".tileset")==Tileset；AssetTypeName 往返；.meta type 串 = "tileset"。

## 5. 出口判据（机器面，M9.md 批① 行映射）

- [x] 无 tilemap 旧档逐位不变：Save 基线夹具比对 + **金回放三档 mismatches=0 实跑**（m8b5 sim-st avg 6.46ms / sim-mt 2.54ms / m8b1 script，2026-11-08 T6）
- [x] RLE 往返 + 黄金向量 + 坏数据族全拒；tilemap 段 roundtrip 不动点 + 替换语义 + 坏段拒载
- [x] StateHash 四钉板（空态零漂移/有则分歧/移除复原/异编码等值）+ 三字段敏感性
- [x] .tileset 解析校验阴/阳 + TypeOf/name；packager 入包直证（真实出包 selfcheck OK + 索引类型串端到端）
- [x] Staged 承载/释放存活/孪生契约（双向：写图+清图）
- [x] 门禁（T6 实测 2026-11-08）：构建零编译警告（全目标）/ ctest **4/4** / engine-tests **35,567**（+203，绊线终值 **35,500**）/ script-tests **2,063 逐位** / vtable **60**（零 Scripting 改动 + layout 守卫机械证）/ 回归 full **27/29 + 两红判定归因**（§8）

## 8. T6 门禁实测与两红判定（2026-11-08）

- **金回放三档**：sim-st `replay=PASS mismatches=0`（avg 6.458ms）/ sim-mt `PASS mismatches=0`（avg 2.544ms）/ script `PASS mismatches=0`——零重录实证兑现。
- **回归 full 27/29**，两红：
  1. **anim-chain zh**（retry 两次均红，flag = pick(click/shift)/create(folder)/reg(create)）= **已登记注入抖动族**（M7a §8 / M8 批⑥b）：隔离复跑 run1 全 YES → OK、run2 同族三 flag 红（1 绿 1 红，绿 run 证路径健康）；en 态回归内绿；批① 零编辑器交互代码改动 → 判抖动非回归（抖动率今日偏高，诚实登记）。
  2. **bench-survivor fps=74 < 76.5**：隔离三连 **68/72/71**——与批⑦（2026-11-03）登记的既有缺口同 band（68–73）；批① 零每帧面（bench 场无 tilemap → StateHash 分支跳过 / Navigation 占位 avg=0.000ms / 余皆装载期代码）→ 归因既有 + 机器态；**重锚待用户拍板**（WIP 敞口②，不改本批判定）。
- **packager 直证**：td-author-path 临时夹具 + ground.tileset 真实出包 → `pkg-selfcheck OK`（files=256 / closureMiss=0 / essentialMiss=0）+ `data/Assets/ground.tileset`+.meta 在包 + 索引 7 条含 tileset 类型串。
- **过程事件**：mutation-audit 并行循环改写靶文件致 T3 首轮编辑被快照还原覆盖——用户拍板 SIGINT 优雅停（finally 无条件还原 7 靶文件 + 基线绿验证），T3 精确重放；**审计现可重跑**（批① 全提交，靶文件 git 干净态）。

## 6. 不在本批（防蔓延）

渲染/chunk 烘焙/walkable 派生/Movement 钳制（②）；自动瓦片（③）；笔刷/TilePalette/Undo（④）；SDK Lemon.Tilemap/Nav（②/④/⑥）；tileset guid→spriteId 解析 + 值域第二级校验（②）；packager CheckDanglingRefs 新引用形覆盖（敞口登记②/⑨）；tileset dependencies[] 提取（随② 解析）。

## 7. 已知坑/风险

- **nlohmann 红线**：TilemapCodec/TilesetAsset 头文件不含 Json（解析留 .cpp，AnimAsset pimpl 先例）；SceneArchive.cpp 已有 Json 域。
- **StagedSceneBuild doc-null 防御**（L25 先例）：tilemap 访问器不得在 ReleaseDocChunk 后 at() doc——独立持有（同 name/ledger）。
- **Save 键序** = nlohmann 字母序（tilemap 排 schemaVersion 后，确定性）——roundtrip 不动点测试钉板。
- **回归期严禁并行 bench/金回放**（自造 GPU 争用教训，M8.5 批⑭）。
- 金回放零重录预期 = 空态零字节 + 无段不写键 + 占位系统未动（NavigationSystem 本批不碰）——三重结构性保证，任一实证红 = 设计漂移红旗停工查因。