# 批④ —— 编辑器 TilePalette：面板解冻 + 笔刷五件 + 笔画 Undo + smoke-tile

Status: done ✅（2026-11-09 机器面收批——T1–T13 全勾销；门禁见 §5/§8；实现详情 [DevLog](../../DevLog/2026-11-09-m9-b4-tilepalette.md)）

> 主题：把批③ 的落笔 API 接上**作者手**——TilePalette 面板解冻一件（AnimationEditor
> 先例）、SceneView 笔刷态 + 五件工具（笔刷/矩形/洪水/取色/擦除）、碰撞标志编辑、
> 笔画级 Undo/Redo、`--smoke-tile` 编辑链回归步；流场箭头 overlay 归 ⑤ 后点亮。
> 设计权威 = [ADR-021 D6/S1](../../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md) +
> [05 §2/§3.3/§7](../../EngineDesign/05-Editor.md) + [M9.md 批④](./M9.md)。
> 出口判据（M9.md 批④ 行）：**零文档画一张图进 Play；Undo/Redo 逐位还原；
> smoke-tile 进回归链**。
> 基线（批③ 后）：回归 full **30 步** / engine-tests **35,748**（绊线 **35,700**）/
> script-tests **2,069** / vtable **63** / ctest 4/4 / 金回放三档零重录。

## 0. 范围与非目标

- **本批只做编辑作者面**：面板 + 五件 + 碰撞/空瓦标志 + 笔画 Undo + smoke-tile。
- **不做**：流场箭头 overlay（⑤ 场落地后点亮）；完整模式栈（05 §3.3 最小形态）；
  多层/逐格碰撞覆写/运行时改图（ADR-021 Non-goals）；椭圆笔刷（D6 已裁）；
  tileset 热重导 live 自动重解析（Panel 装载按 guid+hash 缓存键，Rescan 后下次
  交互重读；自动 watched 重解析登记后续）。
- **素材**：批③ 的 `Samples/Assets/autotile-ground/` 增第 48 瓦 = 透明空瓦
  （`"empty": 47`）——擦除工具有明确落点；生成器可重放，测试仍 hermetic。

## 1. T0 前置核对（2026-11-09，证据行号）

| # | 核对项 | 结果 |
|---|---|---|
| 1 | 面板注册/冻结名单 | `IEditorPanel` 五虚函数（Panel.h:15-33）；唯一登记点 `CreateAllPanels`（Panels.cpp:142-158）；Animation/AnimController 按需窗先例（BuiltInPanels.h:297/637） |
| 2 | 场景/Tilemap 访问 | `EditorContext::ActiveScene()`（EditorContext.h:145）；`Scene::Tilemap/SetTilemap/ClearTilemap/TilemapGen`（Scene.h:118-128）；`ResolveTilemap` 薄壳（EditorContext.h:200-203、.cpp:656-661） |
| 3 | SceneView 输入面 | 相机/DPI/坐标（ViewportPanels.cpp:154-208）；`canInteract` 仲裁（:239）；拾取/Gizmo（:245-305）；overlay 注入（:307-366）；平移右键/中键/Space（:209-234） |
| 4 | Undo 双轨 | `UndoStack`（UndoStack.h:29-45，无合并 API）；属性轨/脚本轨/结构轨（EditorContext.cpp:977-1038）；结构轨重解析（:1034）；上限 100（FIFO） |
| 5 | 落笔 API（批③） | `AutotilePaintTile/PaintGroup/Recompute3x3`（TilemapAutotile.h:13-29）；`WriteTxn` 净变化 + chunk 去重 bump（TilemapAutotile.cpp:31-137）；`TilemapData` 派生快照（Tilemap.h:25-38） |
| 6 | tileset 形状 | `TilesetData`（TilesetAsset.h:24-43）；解析校验（TilesetAsset.cpp）；**无序列化器**（碰撞标志编辑须新增 `SerializeTilesetJson`） |
| 7 | smoke 基建 | 旗标解析（EditorEntry.cpp:111-114）；播种顺序（EditorApp.cpp:274-278）；帧链/捕获/采样/裁决挂点（:826/915/940/992）；通用裁决豁免（:1046）；smoke-tilemap 同族范式（EditorAppSmokeTilemap.cpp 全篇）；输入注入 `SetInputOverride`（EditorAppSmoke.cpp:531+，smoke-drag 帧段） |
| 8 | 资产双击路由 | AssetBrowserPanel.cpp:650-669（sprite/tab/clip/ani/controller/rml/audio 分派）；EditorApp::OpenAnimationEditor 范式（EditorAppActions.cpp:223-248） |
| 9 | overlay 原语 | `PushOverlayQuad/Line/Rect` 世界空间（ViewportRenderer.h:146-149）；像素吸附矩形先例（ViewportPanels.cpp:114-131） |
| 10 | 缩略图 | `CellImageParams` + `AssetGpu().Thumbnail(guid)`（AnimationPanel.cpp:119-187）——TilePalette 瓦格复用同式 |
| 11 | 保存链 | `SceneArchive::Save/Load` tilemap RLE（SceneArchive.cpp:382-391/569-595）；`SaveScene` 原子写（EditorContext.cpp:164-182）；`OpenScene` 清 Undo（:88-89） |
| 12 | 回归链 | `tools/editor-regression.sh:296-301` smoke-tilemap 步；full 30 步；新步插其后 → 31 |
| 13 | 测试落点 | `tests/engine/TilemapTests.cpp`（批③ 落笔/样例）+ `EditorTests.cpp`（editor-core 链接）；`TestMain.cpp` 绊线 |
| 14 | 工作树既有未提交件 | bench 重锚四文件 + demo/svr-test anim 夹具 + `.workbuddy-ai/`——本批不动，提交期分面 |

## 2. 文件级分解

| # | 文件 | 动作 | 估行 |
|---|---|---|---|
| T1 ✅ | `docs/Plans/M9/2026-11-09-b4-tilepalette.md`（本文件） | 文件级分解 + D-④a–j 冻结 + 测试计划 | ~180 |
| T2 ✅ | `Engine/Assets/TilesetAsset.h/.cpp` | 可选 `"empty": <tile 下标>`（缺省 = 无空瓦；越域拒载）+ `SerializeTilesetJson(TilesetData)`（碰撞/空瓦编辑回写；规范化输出） | ~70 |
| T3 ✅ | `Engine/ECS/Tilemap.h` + `Engine/Assets/PlayCaches.cpp` | 快照追加 `uint32_t emptyTile = UINT32_MAX`（Resolve 拷贝；派生不入档不入哈希） | ~8 |
| T4 ✅ | `Editor/Interaction/TileBrush.h/.cpp`（新，editor-core） | `TileTool` 五件枚举 + 共享 `TileBrushState` + `PaintCell/PaintRect/PaintLine/FloodFill/PickTile/DiffTiles/ApplyTileChanges`（纯函数，无 ImGui） | ~180 |
| T5 ✅ | `Editor/EditorContext.h/.cpp` | `TileBrush()` 共享态 + `PushTilemapUndo(name, changes)`（笔画区域变更集；Undo/Redo 精确回写瓦值/walkable/chunk 代数） | ~60 |
| T6 ✅ | `Editor/Panels/TilePalettePanel.cpp`（新）+ `BuiltInPanels.h` + `Panels.cpp` + `Editor/CMakeLists.txt` | 面板：瓦格缩略图/选中瓦详情/五工具条/碰撞 solid + 空瓦指定/新建 tilemap（结构轨 Undo）/Play 只读闸；注册 + 编译 | ~420 |
| T7 ✅ | `Editor/Panels/ViewportPanels.cpp` + `BuiltInPanels.h` | SceneView 笔刷态：hover 格/矩形预览 overlay；LMB 落笔（brush 拖拽插值 / rect 拖框 / flood 点 / eyedropper 点 / erase 拖）；与拾取/Gizmo/平移仲裁；笔画起止快照 → `PushTilemapUndo` | ~220 |
| T8 ✅ | `Editor/App/EditorApp.h/.cpp`/`EditorAppActions.cpp` + `Editor/Panels/AssetBrowserPanel.cpp` | `OpenTilePaletteEditor(guid)`（双击 .tileset / Window 菜单自动列）/ `--smoke-tile` 旗标解析与挂点；smoke 状态结构 | ~90 |
| T9 ✅ | `Editor/App/EditorAppSmokeTile.cpp`（新） | smoke-tile 夹具播种 + 真实输入注入画图 + Undo/Redo 逐位 + 存/重开逐位 + Edit vs Play 逐位 + 碰撞翻转裁决 | ~380 |
| T10 ✅ | `tools/gen-autotile-assets.mjs` + `Samples/Assets/autotile-ground/` | 生成器增透明空瓦 `empty.png` + `"empty":47`；重生成 99 产物；README 更新 | ~30 + 2 资产 |
| T11 ✅ | `tests/engine/TilemapTests.cpp` + `EditorTests.cpp` + `TestMain.cpp` | tileset empty/序列化 roundtrip；TileBrush 五件/差分/Apply；样例 48 瓦防锈；绊线上调 | ~260 |
| T12 ✅ | `Editor/Strings/{en,zh-CN}/panels.json` | `panel.tilepalette` + 工具/提示键双 locale | ~20 |
| T13 ✅ | 门禁 + 收批落账 | 全量实测 + DevLog + M9/WIP/AGENTS/05/06/ADR 修订注记 | 0 |

> 估 ~1.5k 行代码 + 测试 ≤2k 上限；面板与 SceneView 分两个 T 落，超限时按
> ④a（T2–T7 面板+输入）/④b（T8–T11 smoke+素材）拆批的自然断点已在表内。

## 3. 实现级语义定案（ADR 框架内，本文件冻结）

- **D-④a 面板形态**：`TilePalette` 按需窗口（`OpenByDefault=false`），双击 `.tileset`
  或 Window 菜单打开；**默认预停靠 Inspector 同列右栏**（不占默认布局位；避免浮窗
  遮 SceneView 中心——smoke 注入与真人首开都稳定）。Play 中只读（顶部横幅），
  编辑一律落 EditScene。
- **D-④b 目标图 = 场景图**：面板目标 tileset 恒以 `ActiveScene().Tilemap()->tilesetGuid`
  为准（防混用两套 tileset 落笔）；双击 .tileset 仅在场景无 tilemap 时作为新建默认。
  场景无 tilemap = 面板显示新建表单（W/H/Cell + tileset 下拉，默认 40×24、cell 随
  tileset），新建走结构轨 Undo（`SnapshotSceneJson` → `SetTilemap` → `ResolveTilemap`
  → `PushStructuralUndo`）。
- **D-④c 输入仲裁**：仅当 **TilePalette 面板本帧/上帧可见**（`TileBrushState.paletteFrame`
  帧戳）+ 工具 ≠ Select + 非 Play + `tilemap->resolved` + 无文本输入 + 无平移修饰时，
  SceneView 左键进入落笔；落笔优先于拾取/Gizmo/hover 轮廓。右键/中键/Space+左/Alt+左
  平移不变；滚轮缩放不变。面板不可见或工具 Select = 既有选择/Gizmo 路径逐位不变
  （零回归结构保证）。
- **D-④d 五件语义**：
  - **笔刷**：1 格；按住拖拽 = 相邻帧格间做 Bresenham 直线插值（不丢格）。
  - **矩形**：按下记起点、拖拽预览、松开落笔（闭区间、越界裁剪；起点可反向拖）。
  - **洪水**：单击 4 邻域泛洪，只替换与点击格**当前瓦值相同**的连通格；目标 = 选中瓦；
    目标 == 当前值 = no-op；面积天然 ≤ w×h。
  - **取色**：单击把该格瓦号设为选中瓦（图内）；无 Undo、不改图。
  - **擦除**：同笔刷拖动，目标 = tileset `empty` 下标；tileset 无 `empty` = 工具置灰 +
    tooltip（不猜 0 号瓦——样例 0 号是自动瓦变体，误擦即成绘制）。
  - **自动瓦片**：选中瓦 `tileGroups[tile] == autotileGroup` → 逐格走
    `AutotilePaintTile`（批③：写格 + 3×3 重算 + walkable/chunk 同步）；否则精确写该瓦。
    矩形/洪水同协议（逐格落笔，邻域在落笔过程中收敛）。
- **D-④e 笔画 Undo**：一次"按下→松开"（或单击工具一次）= 至多一条记录；记录 =
  笔画**净变化格** `{idx,before,after}`（起笔快照全网格 → 收笔差分；自动瓦 3×3
  连带变化一并入集）。零净变化 = 不压栈。撤销/重做：逐格回写 `tiles` → 由
  `tileSolid` 重导 `walkable` → 受影响 chunk 升序 `++resolveEpoch` bump（跨任意多
  chunk，不套落笔事务的 4 槽上限）；不重解析 tileset。Play 中禁用（既有 Undo 面同款）。
- **D-④f 碰撞/空瓦编辑**：瓦详情栏可改 `solid`（布尔）与"设为空瓦/清除空瓦"；
  写 `.tileset`（`SerializeTilesetJson` 规范化 + 原子写）→ `RescanAssets()` →
  `ctx.ResolveTilemap(ActiveScene())`（walkable/chunk 全量重导）。资产级编辑
  **不进场景 Undo**（git 可回）；写盘失败红字、不置场景 dirty；Play 中禁止。
- **D-④g `.tileset` 可选 `empty`**：`"empty": <tiles 下标>`（缺省 = 无）；值域
  `< tiles.size()`（越域整档拒载红字）；`ResolveTilemap` 拷贝到
  `TilemapData::emptyTile`（`UINT32_MAX` = 无）。样例素材增 48 号透明空瓦（solid=true，
  group=0）+ `"empty":47`——擦除有明确落点。**形状增量键 = 修订注记**（06 §2.2 +
  ADR-021 S1；旧档零感知）。
- **D-④h 视觉**：hover 格 = 1px 世界像素吸附描边；矩形 = 边框预览（不填）；擦除/取色
  各用自己的提示光标不可行（ImGui 光标枚举有限）→ 统一手型 + 面板高亮工具。
  overlay 只进 sceneRT（gameRT 零污染）。
- **D-④i smoke-tile（机器面）**：夹具空目录自播种（project.lemon + 3 瓦 tileset：
  ground/wall(solid)/empty(solid, `empty:2`)，均 group 0——自动瓦语义由单测钉，
  smoke 只证编辑链）；真实 `SetInputOverride` 注入：笔刷拖线 → 矩形拖框 → 洪水单击
  → 取色单击 → 擦除拖线（五工具全走输入仲裁）；断言瓦值图样；Undo/Redo 用
  `SceneArchive::Save` 串**逐字节**对比；`SaveScene` → `OpenScene` 重开逐字节同；
  Edit vs Play gameRT 逐位同（批② 同款口径）；碰撞翻转（wall.solid → walkable 0/1）；
  末帧裁决 `smoke-tile: ... => PASS`。与 `--smoke` 通用裁决解耦（不设 `launch.smoke`，
  回归 grep_step 单跑双判）。
- **D-④j 测试分层**：纯逻辑（TileBrush 五件/差分/Apply、tileset empty/序列化）进
  `lemon-tests`；面板/输入/存读链进 smoke；不新增编辑器 UI 单测面。

## 4. 测试计划

- **Tileset 族**（TilemapTests）：`empty` 缺省 = `UINT32_MAX`；`empty` 合法解析；
  越域（= tiles.size()/负数/非整数）拒载；`SerializeTilesetJson` 对样例/夹具
  parse→serialize→parse 等值（含 solid/group/autotile/empty）；碰撞翻转后 roundtrip。
- **TileBrush 族**（EditorTests）：`PaintCell` 精确瓦/自动瓦组（掩码变体）/擦除空瓦/
  越界 no-op；`PaintRect` 闭区间/反向拖/裁剪；`PaintLine` 对角插值不丢格；
  `FloodFill` 连通域/边界/同值 no-op；`PickTile` 图内/图外；`DiffTiles` 净变化集；
  `ApplyTileChanges` 回写 + walkable + 受影响 chunk 恰好 bump（升序、跨 >4 chunk）。
- **样例防锈**（TilemapTests）：48 瓦 = 47 变体（group1）+ 1 空瓦（group0/solid）；
  `empty == 47`；48 PNG/meta 在场；表仍等于 `BuildAutotileTable(identity)`。
- **smoke-tile**：五工具输入注入图样 + Undo/Redo 逐字节 + 存/重开逐字节 +
  Edit/Play gameRT 逐位 + solid 翻转 walkable + 裁决行 PASS。
- **回归/金回放**：smoke-tile 插 smoke-tilemap 后（30→31 步）；金回放三档预期零重录
  （无 tilemap 场景不触新代码；面板/输入只在显式打开时生效）。

## 5. 出口判据（机器面，M9.md 批④ 行映射）

- [x] 零文档画一张图进 Play：smoke-tile 夹具（新建 tilemap → 五工具 → Play 逐位同）
- [x] Undo/Redo 逐位还原：场景 JSON 串前后逐字节相等（笔画合并 = 每条一笔）
- [x] 画→存→重开逐位一致：`SaveScene` + `OpenScene` 后 `SceneArchive::Save` 逐字节同
- [x] 碰撞标志编辑：tileset.solid 翻转 → ResolveTilemap → walkable 翻转（smoke 实证）
- [x] smoke-tile 进回归链（full 31 步）；面板/笔刷不改变既有场景行为
- [x] 门禁：构建零新增警告 / ctest 4/4 / engine-tests 增量 + 绊线上调 /
      script-tests 逐位 / vtable 63 / 金回放三档 mismatches=0 / 素材 `--check` 幂等

## 6. 不在本批（防蔓延）

流场箭头 overlay（⑤ 后点亮）；完整编辑器模式栈（05 §3.3 最小形态）；多层 tilemap /
逐格碰撞覆写 / 运行时改图 SDK；椭圆笔刷；tileset 热重导 live 自动重解析；
笔刷尺寸/随机瓦/图章（后续触发）；TD 摆塔状态机（⑦）。

## 7. 已知坑/风险

- **面板停靠抢标签**：AnimController 实测预挂 bottomId 会抢 Animation 活动标签 →
  本面板预挂右栏（Inspector 组），不预挂 bottom；smoke 打开面板后视口注入点仍可用。
- **帧戳可见性**：SceneView 先于 TilePalette 绘制（注册序）——可见性用帧戳
  （`ImGui::GetFrameCount()`），不要用"本帧 reset + 面板置位"（顺序差一帧恒假）。
- **矩形/洪水逐格自动瓦收敛**：后画的格会重算前格 3×3；禁止"先写种子再统一重算"
  与批③ 事务重复计变化——统一走 `AutotilePaintTile`，最终态必然收敛。
- **Undo 网格快照体积**：起笔复制全网格（≤1024²×4B = 4MB 瞬时）+ 收笔差分；
  记录只存变化格。不要每格一条记录（拖拽爆炸）。
- **Undo/Redo 的 chunk bump 上限**：落笔事务 4 槽是"单格 3×3"上限；笔画可跨任意
  chunk——Undo 应用必须动态收集全部受影响 chunk 再升序 bump。
- **空瓦不猜 0**：样例 0 号是自动瓦满瓦变体；无 `empty` 键时擦除必须置灰。
- **双 tileset 混用**：面板目标恒随场景图；双击另一个 .tileset 不得改已建图的 tileset。
- **smoke 输入注入与面板遮挡**：TilePalette 与 Scene/Game 同标签组会抢活动页 →
  预挂右栏；注入前取 `SceneViewPanel::LastVp*` 屏幕矩形，先点一次视口聚焦。
- **碰撞编辑写盘后缓存**：`RescanAssets` 后 DB 条目 hash 变 → 面板缓存键
  （guid+hash）必须重读，否则 solid 复选框回跳旧值。
- **样例素材改动**：48 瓦 = 47 变体 + 空瓦；`TestAutotileSampleAsset` 的 47 断言、
  `--check` 产物数（97→99）、README 同步；GUID 段续用 `6a47…`（空瓦 `…30`）。
- **回归期严禁并行 bench/金回放**（自造 GPU 争用，M8.5 批⑭）。
- **工作树既有未提交件**（bench 重锚四文件 + demo/svr-test anim 夹具 + `.workbuddy-ai/`）：
  本批不动；提交期分面。

## 8. T13 门禁实测（2026-11-09）

- **构建**：全目标零错误零新增警告（仅既有 ld duplicate libraries 提示）。
- **ctest**：4/4（engine-tests / imgui-isolation / script-tests / pkg-pe-selftest）。
- **engine-tests**：**35,786**（+38：tileset empty/序列化 roundtrip + 样例空瓦
  + TileBrush 五件/差分/Apply；绊线 35,700→**35,750**）。
- **script-tests**：**2,069 逐位**（无 SDK/vtable 改动；vtable **63**）。
- **回归 full**：**PASS=31 FAIL=0**（新增 smoke-tile 步；bench-survivor **88** ≥ 65）。
- **金回放三档**：sim-st `mismatches=0` / sim-mt `mismatches=0` / script
  `mismatches=0`（PASS）——零重录。
- **素材生成器**：`node tools/gen-autotile-assets.mjs --check` → **99 产物逐字节一致**
  （47 变体 PNG/meta + 空瓦 PNG/meta + `.tileset` + meta + README）。
- **smoke-tile**：五工具/Undo/Redo/存读/Edit-Play/复原/碰撞 15 位全 1 → PASS。
