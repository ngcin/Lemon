# M9 批④ 编辑器 TilePalette —— 面板解冻 + 笔刷五件 + 笔画 Undo + smoke-tile

- 日期：2026-11-09（机器面当日收批）
- 批文件：[2026-11-09-b4-tilepalette.md](../Plans/M9/2026-11-09-b4-tilepalette.md)
- 设计权威：[ADR-021 D6/S1](../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md)；[05 §2/§3.3/§7](../EngineDesign/05-Editor.md)；[M9.md 批④](../Plans/M9/M9.md)
- 上游：批① 数据面 / 批② chunk 烘焙 + 派生快照 / 批③ 47 类规则 + 落笔 3×3

## 1. 做了什么

1. **TilePalette 面板解冻**（`Editor/Panels/TilePalettePanel.cpp`，按需窗
   `OpenByDefault=false`，预停靠 Inspector 右栏）：瓦格缩略图网格 / 选中瓦详情 /
   五工具条 / 新建 tilemap（结构轨 Undo）/ Play 只读；AssetBrowser 双击 `.tileset`
   + Window 菜单进入（`EditorApp::OpenTilePaletteEditor`）。
2. **五件笔刷**（`Editor/Interaction/TileBrush.h/.cpp`，editor-core 纯逻辑）：
   - 笔刷 = 1 格 + 拖拽 Bresenham 插值（不丢格）；矩形 = 闭区间拖框（越界裁剪/
     反向拖）；洪水 = 4 邻域同值连通域；取色 = 读格瓦号；擦除 = tileset 空瓦；
   - 自动瓦组瓦 → 逐格 `AutotilePaintTile`（批③ 3×3 重算 + walkable/chunk 同步）。
3. **SceneView 笔刷态与输入仲裁**（`ViewportPanels.cpp`）：面板可见性用帧戳
   （`TileBrushState.paletteFrame`；Scene 注册序在前）；工具 ≠ Select + 非 Play +
   tilemap resolved + 无文本输入 + 无平移修饰 → 左键落笔优先于拾取/Gizmo；
   右键/中键/Space+左/Alt+左平移与滚轮缩放不变；hover 格 + 矩形预览 overlay
   （只进 sceneRT）。
4. **笔画 Undo**（`EditorContext::PushTilemapUndo` + `ApplyTileChanges`）：起笔
   全网格快照 → 收笔净变化格集（自动瓦 3×3 连带变化入集）→ 一次按下→松开 = 至多
   一条记录；撤销/重做逐格精确回写（walkable 重导 + 受影响 chunk 任意多枚升序
   `++resolveEpoch`）；零净变化不压栈；Play 禁用。
5. **碰撞/空瓦编辑**：瓦详情 solid 复选框 + 设为/清除空瓦 → `SerializeTilesetJson`
   规范化 + 原子写 + `RescanAssets` + `ResolveTilemap`（walkable/chunk 全量重导；
   资产级不进场景 Undo）。
6. **`.tileset` 可选 `"empty"` 增量键**（D-④g）：解析值域 `< tiles 数`；`TilemapData`
   快照 `emptyTile`（`UINT32_MAX` = 无）；样例素材增 48 号透明空瓦（solid=true、
   group=0）+ `"empty":47`——擦除工具有明确落点。
7. **`--smoke-tile` 编辑链冒烟**（`EditorAppSmokeTile.cpp`）：空目录自播种
   （project + 3 瓦 tileset + 无图场景）→ TilePalette 新建 20×12 图 → 真实
   `SetInputOverride` 注入五工具画图 → Undo/Redo 场景串逐字节 → Save/OpenScene
   逐字节 → Edit vs Play gameRT 逐位同 → ExitPlay 复原逐位同 → solid 翻转 walkable；
   裁决 `smoke-tile: ... => PASS` 进回归 full。

## 2. 冻结语义（批文件 D-④a–j）

- 面板目标 tileset 恒随场景 tilemap（防双 tileset 混用）；双击仅在场景无图时作
  新建默认。
- 输入仲裁 = 面板可见 + 工具 ≠ Select + 非 Play + resolved + 无文本输入/平移修饰；
  其余输入路径逐位不变（零回归结构保证）。
- 擦除不猜 0 号瓦：tileset 无 `empty` → 工具置灰 + tooltip。
- 笔画 Undo 粒度 = 手势；记录只存净变化格（非全场景 JSON）；Play 中整面禁用。
- solid/empty 写入 = 资产文件（不进场景 Undo；写失败红字、不改数据）。
- overlay 只进 sceneRT；gameRT 捕获零污染（smoke 逐位同实证）。

## 3. 测试与门禁（2026-11-09 实测）

- **tileset 族**：`empty` 缺省 = 无空瓦；合法解析；越域拒载；`SerializeTilesetJson`
  parse→serialize→parse 等值（name/cell/tiles/autotile/empty）；solid 翻转 + empty
  保留 roundtrip；`!ok` 拒序列化。
- **TileBrush 族**：笔刷精确瓦/越界/坏瓦号；矩形反向拖 + 裁剪；直线对角不丢格；
  洪水墙体阻断 + 同值 no-op；取色图内/图外；自动瓦孤岛/南北邻接/擦除回退；
  差分全集 + Undo/Redo 逐位 + walkable 重导 + 跨 6 chunk bump。
- **样例防锈**：48 瓦 = 47 变体（group1）+ 空瓦（solid/group0）；`empty == 47`；
  48 PNG/meta 在场；256 表仍等于 `BuildAutotileTable(identity)`。
- **smoke-tile**：五工具输入图样 + Undo/Redo 逐字节 + 存读逐字节 + Edit/Play 逐位 +
  复原逐位 + 碰撞翻转。
- **门禁**：构建零新增警告 / ctest **4/4** / engine-tests **35,786**（+38，绊线
  **35,750**）/ script-tests **2,069 逐位** / vtable **63** / 回归 full **31/31**
  （新增 smoke-tile 步；bench-survivor **88** ≥ 65）/ 金回放三档 mismatches=0
  （sim-st / sim-mt / script）/ `gen-autotile-assets.mjs --check`
  **99 产物逐字节一致**。

## 4. 决策与偏离

- **空瓦走 `.tileset` 可选键**（而非踩 0 号瓦/越域名）：样例 0 号是自动瓦变体，
  误擦即成绘制；可选键对旧档零感知（缺省 = 无空瓦），且碰撞/渲染/哈希面零语义漂移。
  形状增量键已在 06 §2.2 + ADR-021 S1 加了修订注记。
- **Undo 记录存净变化格而非全场景 JSON**：ADR D6 明示"笔画区域快照 + 连续拖拽合并"；
  全场景 JSON 在 100 条上限下会放大编辑成本（每次笔画一次全场景序列化）。记录应用
  不走 3×3 收敛（直接回写最终值），保证逐位还原。
- **面板预停靠右栏**（不是 bottom）：AnimController 预挂 bottomId 抢 Animation 活动
  标签的实测教训；右栏也让 SceneView 中心注入点保持可用（smoke 稳定性）。
- **smoke 用真实输入注入**（不是纯语义钩子）：输入仲裁是本批最大风险面；五工具
  全走 `SetInputOverride`，undo/存读/Play 用语义直调（机器证明目标不同）。
- 无 SDK/vtable 改动（编辑器内部面）；回归步 **30→31**（+smoke-tile）。

## 5. 交接 / 风险

- 批⑤ FlowField 可直接消费 tilemap walkable；本批笔画 Undo 的 `ApplyTileChanges`
  只动瓦值/walkable/chunk 代数，不触 NavField（⑤ 尚未存在）。
- 批⑦ TD 模板的地图作者面已具备：新建图 → 五工具 → solid/empty 编辑 → Play。
- 已知边界：无多层/逐格碰撞覆写（ADR-021 Non-goals）；tileset 热重导 live 自动
  重解析未做（面板按 guid+hash 缓存键，Rescan 后下次交互重读）；椭圆笔刷已裁。
