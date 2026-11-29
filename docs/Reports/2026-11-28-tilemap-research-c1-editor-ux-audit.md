# C1 — Lemon 瓦片地图编辑器现状体验盘点（只读代码与文档审计）
> **归档注**：调研日期 2026-11-28 · 执行者 = GLM-5.3-Flash 只读调研子智能体 · 性质 = 一次性快照，产出后不再更新；正文逐字保留，行号为 2026-11-28 工作区实读。
> 原始临时路径：`/tmp/lemon-tilemap-research/C1-lemon-tilemap-editor-ux-audit.md`（同目录 json/html 抓取原始件按归档口径不收）。
> 五路调研总纲与索引：[2026-11-28-tilemap-authoring-research.md](./2026-11-28-tilemap-authoring-research.md)。


日期:2026-11-28。范围:只读,零改动,未构建未运行。所有行号以本日工作区实读为准。

---

## 1. 今日作者旅程:从「建瓦片集」到「画一张带自动过渡的地图 → Play」

数据模型前提:`.tileset` 每瓦 = `{sprite guid, solid, group}`(`Engine/Assets/TilesetAsset.h:26-30`),`group` 语义 = **自动瓦片连通分组,0 = 不参与**(`TilesetAsset.h:29`);每个 tileset 至多一个自动瓦组(`autotile.group` 单值 + `maskToTile[256]`,`TilesetAsset.cpp:71-97`)。场景 tilemap 层内值 = tiles[] 下标,未画 = 哨兵 `kNoTile=UINT32_MAX`(`Engine/ECS/Tilemap.h:25-26,60`)。

### 步 1 — 获得 .tileset 资产 【摩擦:高】
- 用户操作:编辑器内**没有「新建 .tileset」入口**。三条路:
  a. 用 TD 模板建项目,自带 `td-gfx.tileset`(仅 3 瓦、无自动瓦段)——生成于 `Editor/Templates/TdTemplateGen.cpp:197-208`;
  b. 从 `Samples/Assets/autotile-ground/` 拷贝现成的 47 变体自动瓦样例(47 张 32×32 程序化 PNG + empty.png + autotile-ground.tileset),重生成命令 `node tools/gen-autotile-assets.mjs`(`tools/gen-autotile-assets.mjs:1-33`;README `Samples/Assets/autotile-ground/README.md`);
  c. 手写 JSON + 离线手写 `.meta` 写 GUID(引用方需 16 位 hex guid,`docs/Plans/M9/2026-11-26-q2-combat-scene-validation.md:147`)。
- 代码入口:解析 `Engine/Assets/TilesetAsset.cpp:25-100`(坏档拒载);打开通道 = AssetBrowser 双击(`Editor/Panels/AssetBrowserPanel.cpp:1676-1678` → `Editor/App/EditorAppActions.cpp:247-255`)或 Window 菜单按需窗(`Editor/Panels/Panels.cpp:157-159`)。
- 理由:作者无法从零在编辑器内起步;样例素材是程序化占位图,真美术 47 变体必须离线备齐 47 张 PNG(见步 2)。

### 步 2 — 素材约束:一瓦一张 PNG 【摩擦:高】
- 债务 G2:「瓦片必须一瓦一张 PNG,不能引用切片格子」(`docs/Plans/M9/2026-11-26-q2-combat-scene-validation.md:166`)。47 变体 = 47 张独立 PNG;图集素材要离线切图。相邻缺口 G3:精灵键表 64 槽,「瓦种类必须很少」(同文件 :167)。

### 步 3 — 打开 TilePalette、新建 tilemap 【摩擦:低】
- 双击 `.tileset` → TilePalette 预停靠 Inspector 右栏(`EditorAppActions.cpp:247-255`;停靠 `EditorAppChrome.cpp:77-79`)。
- 场景无图时面板显示「新建 Tilemap」表单:tileset 下拉 + 宽/高(1–1024)/格(1–256)→ 建 20×12 等网格,单层 Ground(order −32768、参与碰撞),整图哨兵未画(`Editor/Panels/TilePalettePanel.cpp:572-631` DrawCreateForm → `:115-156` CreateTilemap;结构轨 Undo `:154`)。一场景一张图。

### 步 4 — 把瓦片弄进调色板 【摩擦:中】
- 「+」尾格 popup 表单:选精灵(下拉或拖入)+ solid + group → 添加(`TilePalettePanel.cpp:517-570` DrawAddTileForm;入口 `:369-408`);或从资源面板**拖 sprite 直接入网格** = 快速追加(solid=false, group=0,`:389-405`)。
- 写入 = `AddTile`(`:177-206`)→ `assets::AppendTile` **append-only**(只准尾部追加,不提供删除/中段插入——场景按 tiles 下标引用,插删会移位改坏已有地图,`Engine/Assets/TilesetAsset.h:54-59`);添加后自动选中新瓦(`:203-204`)。
- 理由:添加是 UI 化的(M9 S2),但一次一瓦、无批量、无删除;47 变体靠 UI 逐个加做不到(见步 5)。

### 步 5 — 47 瓦的加入顺序/规则 【摩擦:高——UI 根本做不完】
- 样例 tileset 的排列契约:47 个变体瓦占 tiles[0..46],**按 canonical 掩码升序**,全 group=1;empty 瓦 = 下标 47;`maskToTile[256]` 表值 = canonical 序号(`tools/gen-autotile-assets.mjs:167-178`)。
- 解析期校验:maskToTile 恰 256 项、值域在 tiles 内、**表值瓦必须 group == autotileGroup**、256 表须与 47 类等价类规则一致(`TilesetAsset.cpp:76-95`;规则单源 `Engine/ECS/AutotileRule.h:26-38`,47 = 1+4+8+2+16+16,角落位仅当相邻两边均在)。
- **maskToTile 编辑不做 UI**——「继续走 tools/gen-autotile-assets.mjs 生成器」(`docs/Plans/M9/2026-11-25-s2-tileset-add-tile-ui.md:14`)。即:作者想给自己的美术做一套自动瓦,只能改脚本/手写 256 项 JSON;UI 加瓦组(group 拉到 1)不会自动生成表,不构成可用的自动瓦。

### 步 6 — 选瓦与落笔:画的是「组」,不是具体瓦 【摩擦:中】
- 调色板单选一格 = `tb.selectedTile`(`TilePalettePanel.cpp:331`;跨面板共享态 `Editor/Interaction/TileBrush.h:22-32`)。
- SceneView 切 Brush 工具,左键落格 `PaintCell`,拖动走 `PaintLine` 防丢格(`Editor/Panels/ViewportPanels.cpp:360-383`)。
- **若所选瓦 group == 活动层自动瓦组,落什么瓦都会被引擎改写**为 `maskToTile[邻域掩码]` 变体(`Engine/ECS/TilemapAutotile.cpp:128-131`)——作者画的是地形语义,变体自动选;选非组瓦 = 精确落瓦。选组内某个「边缘变体」想手摆是做不到的。

### 步 7 — 擦除与邻域重算 【摩擦:低】
- Erase 工具 = 写哨兵 `kNoTile`(恒可用,M12 ⑤a 起不再依赖 tileset.empty 键;`ViewportPanels.cpp:313,323`;裁决 `docs/Plans/M12/2026-11-28-b5a-layer-hierarchy.md:74` D-⑤a-6)。
- 每次落笔/擦除后重算落点 **3×3 邻域**(跳过中心)内所有自动瓦组格:每格重取 8 邻掩码 → 查表换变体(`TilemapAutotile.cpp:117-137`);图外邻居 = 不连通(`TilemapAutotile.h:5`)。净变化 ≤9 格/chunk ≤4,升序 bump chunkEpoch(`TilemapAutotile.cpp:26-68`)。

### 步 8 — Undo 粒度与范围 【摩擦:低(瓦)/高(tileset)】
- **瓦片 = 笔画级**:起笔全网格快照 → 收笔 `DiffTiles` 净变化格 → `PushTilemapUndo`(一次拖拽/一次矩形/一次洪水 = 一条;`ViewportPanels.cpp:352-353,369-375,390-398`;`Editor/EditorContext.cpp:1245-1261`)。撤销走 `ApplyTileChanges` 逐位回写、不走 3×3 收敛(`TileBrush.cpp:154-184`;`TileBrush.h:5-6`),多图层记 layerId。
- **tileset 资产编辑(添加/换贴/组/solid)不进 Undo**——「写盘走 .tileset 原子写 + 资产 Rescan,资产级,不进场景 Undo」(`TilePalettePanel.cpp:4-5`、`docs/Manual/15-tilemap.md:66-67`)。误改组号只能再手改回去。

### 步 9 — Play 【摩擦:低】
- Ctrl+P 进 Play;Play 中瓦片模式整体关闭(`ViewportPanels.cpp:320` `!ctx.Playing()`),面板黄字「只读」(`TilePalettePanel.cpp:758-759`)。Stop 后可继续画。

---

## 2. 工具清单矩阵

| 工具 | 状态 | 位置/证据 |
|---|---|---|
| 单击画 | **有** | Brush 落格 `ViewportPanels.cpp:366` → `PaintCell`(`TileBrush.cpp:29-36`,单格) |
| 拖画 | **有** | 帧间 Bresenham `PaintLine` 防丢格 `ViewportPanels.cpp:377-383`(`TileBrush.cpp:38-61`) |
| 直线工具(两点直线 UI) | **无**(逻辑有) | `PaintLine` 纯函数已在,仅作拖画内plement;无独立工具项(`TileBrush.h:17` 枚举 6 件无 Line) |
| 矩形 | **有** | Rect 工具拖框 + 松开落笔 `ViewportPanels.cpp:354-359,385-399`(`PaintRect` `TileBrush.cpp:63-80`,越界裁剪) |
| 填充桶(连通) | **有** | Flood 工具,4 邻域同瓦值连通 `TileBrush.cpp:82-117`;分发 `ViewportPanels.cpp:348-353` |
| 填充桶(全图) | **无** | 无「全图替换」;Rect 全图可替代,无专按钮 |
| 吸管/取色 | **有** | Eyedropper,跨层自上而下取色并切到命中层 `ViewportPanels.cpp:340-347`(`PickTileAcrossLayers` `TileBrush.cpp:127-141`) |
| 橡皮/哨兵擦除 | **有** | Erase → `kNoTile` 哨兵 `ViewportPanels.cpp:313,323`;M12 ⑤a D-⑤a-6 |
| 图案/随机笔刷 | **无** | 「笔刷尺寸/随机瓦/图章(后续触发)」`docs/Plans/M9/2026-11-09-b4-tilepalette.md:150` |
| 3×3 / 9-slice 盖章笔刷 | **无** | 同上「图章」未做;TileTool 枚举仅 6 件(`TileBrush.h:17`) |
| 旋转/翻转瓦 | **无** | 渲染包级有 `kInstFlipX/kInstFlipY` 位(`Engine/Renderer/Renderable.h:73,91`),但 tileset/瓦片路径无数据位、无 UI |
| 选区与复制粘贴 | **无**(瓦面) | 实体有 Ctrl+C/V/D(`EditorAppChrome.cpp:561-566`);瓦无选区概念 |
| 笔画级撤销 | **有** | 起笔快照→收笔差分→单条 Undo(见 §1 步 8);上限 100 条 FIFO(`Editor/Tooling/UndoStack.h:16`) |
| 落笔预览/幽灵瓦 | **部分** | hover 格高亮框 + 矩形拖框预览(`ViewportPanels.cpp:489-505`,色 `:56-57`);**无幽灵瓦图像**(不预显将落的变体贴图) |
| 越界回落 | **有**(两义) | 画越界格 = no-op(`TileBrush.cpp:31`);换层 tileset 越界瓦回落未画并 Console 报数(`InspectorPanel.cpp:2153-2198`,R5) |
| 锁定层挡笔刷 | **有** | `paintAllowed = enabled && !LayerLocked` `ViewportPanels.cpp:317-318`;锁定/停用黄字+工具禁用 `TilePalettePanel.cpp:719-733` |
| 绘制时平移相机 | **有** | 右/中键拖或 Space/Alt+左平移(`ViewportPanels.cpp:275-297`);panMod 按住时左键不落笔(`:335`),平移与瓦模式并存 |
| 吸附 | **天然有**(瓦)/无开关(实体) | 瓦坐标 = `floor(mouseWorld/cell)`(`:327-328`);网格线「纯视觉」,无实体吸附开关(`:487`) |

**「落笔 3×3」定论:指 3×3 邻域自动重算,不是 3×3 画笔。**证据链:① `TileBrush.h:3`「落笔语义 = 批③ AutotilePaintTile(写格 + 3×3 重算 + 合并 walkable/chunk 同步)」;② `PaintCell` 恒写 1 格(`TileBrush.cpp:35` 返回 `{1, up.changedTiles}`);③ `AutotilePaintTile` 落 1 格后 `RecomputeNeighborhood(skipCenter=true)`(`TilemapAutotile.cpp:135-136`);④ M9 批③ 批名即「自动瓦片 47 变体——规则表 + 落笔 3×3 重算」(`docs/DevLog/2026-11-09-m9-b3-autotile-47.md:1`)。笔刷尺寸概念不存在(笔刷尺寸/图章列为后续,b4 批文件 :150)。

---

## 3. 自动瓦片的作者侧机制

- **UI 呈现:无。**47 类规则在 UI 上零呈现——没有「用这一组去画」的地形笔,也没有变体预览页;作者唯一用法 = 选组内任一瓦落笔、引擎自动改写变体(§1 步 6)。05 编辑器设计表原本写过「图块选择(含自动瓦片变体预览)」(`docs/EngineDesign/05-Editor.md:43,217`),现行实现只有整图缩略网格 + 组号角标(`TilePalettePanel.cpp:346-356`);D6 修订只收窄了笔刷五件、裁了椭圆笔刷,变体预览后续未再出现(`05-Editor.md:219`)。**只能先画后自动修**。
- **多组相邻(两套自动瓦挨着):不支持。**派生快照每层只有单 `hasAutotile/autotileGroup/maskToTile`(`Engine/ECS/Tilemap.h:67-69`),掩码位只对「同 autotile 组」邻居置位(`TilemapAutotile.cpp:102-104`)。异组瓦相邻 = 互视为断开,各自算各自的边——**两地形交界处没有过渡瓦**,系统层无解;作者的绕法是分两层各用一套 tileset 叠放(M12 多层已支持)。
- **solid/group 编辑入口:**瓦详情表单 solid 勾选 + group DragInt(`TilePalettePanel.cpp:488-511` → `SetTileSolid :158-175` / `SetTileGroup :208-238`);两道防线:自动瓦表引用瓦拒移出组、空瓦拒入自动组(`:220-232`)。写入即落盘(资产级,无 Undo)。
- **手动改单格是否破坏自动结果:**非组瓦落进自动瓦区域 = 该格脱离自动面(`RecomputeCell` 只重算 `GroupOf==autotileGroup` 的格,`TilemapAutotile.cpp:70-75`),邻格重算把它当断开——不是「破坏」,是「挖洞」;想恢复就再画组瓦。**组内变体无法手动钉住**:选边缘变体落笔也会被改写为按当前邻域的变体。
- **重画触发条件:**仅当落点 3×3 内有落笔/擦除;没有全图重算入口。**换 maskToTile 表后已画地图不自动重贴变体**——ResolveTilemap 只重建派生快照(solid/group/表),已存的 tiles 下标不动;作者要「重修边」得逐笔重涂或清层重画(层清空入口在检查器图层页,`InspectorPanel.cpp:2222-2227`)。

---

## 4. TilePalette 面板能力与局限

- **选择模型:单选。**`TileBrushState::selectedTile` 单 uint32(`TileBrush.h:24`);无多选、无按组选、无「最近使用」。选格即详情(`DrawTileDetails :412-513`)。
- **图层条:**活动层下拉 + 眼睛(启停,持久)+ 锁(会话态)——`DrawLayerBar :638-698`;切层即换调色板来源(「目标 tileset 恒随活动层」`:4` 头注、`OnGui :760-776`)。层拖序/建删复制在层级树(见 §5)。调色板内无层拖序。
- **缩略图:整图缩略。**`app.AssetGpu().Thumbnail(guid)`(`:335`;`Editor/Assets/AssetGpuCache.h:45-46`)= 每资产一张全图缩略;同一图集引用多瓦会显示同一张图;缺失时灰底 + 下标数字(`:338-345`)。
- **滚动/搜索:**固定 196px 高 child 网格可滚(`:320`),36px 格;**无搜索、无过滤、无分组、无收藏**;上百瓦 = 长列表平铺滚。大瓦片集可用性依赖 tooltip(`tilemap.tile_fmt` = 下标+组,`:360-365`)和角标(solid 红 / g<组号> 蓝,`:346-356`)。
- **新建 tilemap 表单 + 流场箭头开关 + Play 只读黄字 + 错误红字**(`OnGui :740-798`)。
- **i18n key 清单(前缀):**`tilemap.*`(panels.json,47 key:六工具 tool_*、create_* 表单、err_* 七种、layer_* 条/后缀/hint、add_*/solid/group/pick_sprite 等);`hier.layer_*`(hierarchy.json,20 key:建/删/复/改名/移上移下/眼/锁/全显/全解);`insp.layer_*`(inspector.json,21 key:位置/顺序/tileset/碰撞/启用/锁/统计/清空/删除/信息行);另有 `panel.tilepalette`、`assets.type.tileset`、`assets.primary.tileset`。key 面反推功能面:无任何 terrain/variant/stamp/pattern/search 相关 key——与「无地形笔、无图章、无搜索」一致。

---

## 5. SceneView 侧的瓦片模式

- **工具切换:**瓦片六工具按钮在 TilePalette 面板内(`DrawTools :700-738`,窄面板折 3×2 `:716`);**主工具栏/快捷键里没有瓦片工具**。实体工具 Q/W/E/R = Select/Move/Rotate/Scale(`Editor/App/EditorAppChrome.cpp:588-591`),与瓦片工具是两套并行体系。
- **模式仲裁:**`tileMode = TilePalette 最近绘制帧可见(帧戳 D-④c) ∧ tool≠Select ∧ 非 Play ∧ 有图 ∧ 活动层就绪 ∧ 无实体拖拽`(`ViewportPanels.cpp:303-323`);tileMode 时左键不进实体拾取(`:422` `!tileMode` 守卫);画完切回 Select 才能点实体(`docs/Manual/15-tilemap.md:57`)。
- **鼠标事件分发:**clicked → 按工具分派 Eyedropper/Flood/Rect-arm/Brush·Erase-start(`:339-367`);笔画中 `PaintLine` 补格(`:369-383`);矩形松开落笔(`:385-399`);工具/面板中途关闭仍收笔入 Undo 不丢记录(`:400-416`)。
- **笔刷光标与预览:**hover 格高亮描框(kTileHoverColor 绿,`:491-495`)+ 矩形拖框预览(kTileRectColor,`:496-505`);无自定义光标形状、无幽灵瓦贴图预览。
- **快捷键表(编辑器全局,grep 汇总):**Q/W/E/R 实体工具;Ctrl+Z / Ctrl+Y 撤销/重做(`EditorAppChrome.cpp:593-599`);Ctrl+P Play(`:600-606`);Ctrl+C/V/D、Delete 实体(`:561-585`);F 聚焦选中(`ViewportPanels.cpp:482-483`);Esc 取消拖拽(`:469`);Space/Alt 平移修饰(`:296-302`)。**瓦片六工具无快捷键**(仅面板按钮);`docs/Plans/M9/2026-11-09-b4-tilepalette.md:18-21` 完整模式栈未做,快捷键也从未登记。

---

## 6. 文档与走查中已登记的 tilemap 反馈/债务/占位

**批文件「不做/后续批」占位:**
- M9 b4(TilePalette 原批):「不做:…完整模式栈(05 §3.3 最小形态);多层/逐格碰撞覆写/运行时改图(ADR-021 Non-goals);椭圆笔刷(D6 已裁);tileset 热重导 live 自动重解析(…自动 watched 重解析登记后续)」(`docs/Plans/M9/2026-11-09-b4-tilepalette.md:18-21`);「笔刷尺寸/随机瓦/图章(后续触发)」(`:150`)。
- M9 S2:「删除不做:须先跨场景引用扫描 + 拒删保护,登记独立后续批」(`2026-11-25-s2-tileset-add-tile-ui.md:13`);「自动瓦 47 变体表(maskToTile)编辑不做:继续走 tools/gen-autotile-assets.mjs 生成器」(`:14`);移交细节「跨场景引用扫描(*.scene tilemap 段 + prefab)+ 被引用拒删红字 + 未引用回收(注意 emptyTile/maskToTile 指向该瓦的情形)」(`:50`)。
- M9 b9 收官:「不做:批⑥ 防封路预检(按需挂起,无消费者);A*/FindPath/Lemon.Nav(同上)」(`2026-11-13-b9-closeout.md:12`)。
- M12 b4:「视口外 chunk 跳过本段不做(触发条件入 ADR-027 D12 追记)」(`docs/Plans/M12/M12.md:41`)。
- Q2 combat 验证(债务登记):G2「瓦片必须一瓦一张 PNG,不能引用切片格子(Engine/Assets/TilesetAsset.h)| Dungeon 图集要离线切图 | 写切图脚本」(`2026-11-26-q2-combat-scene-validation.md:166`);G3「精灵键表只有 64 槽…瓦种类必须很少」(`:167`)。

**走查清单(均「待用户窗口」未执行):**
- M9 走查 A 段 A1–A11:零文档画 TD 地图(双击开面板/笔画 Undo/矩形自动衔接/洪水不越墙/取色/擦除重算外框/47 变体接缝/solid 绕行/流场箭头/存开一致/Select 不吞点击)(`docs/Plans/M9/2026-11-13-walkthrough-m9.md:32-51`)。
- M12 b6 走查:跨页并列稳定序 A1–A3 + 图层页信息行 B1–B4(`docs/Plans/M12/2026-11-28-walkthrough-m12-b6.md:19-34`)。
- AGENTS.md「待用户」:M9 真人走查与 M12 真人观感窗口(批③ 旧档迁移/批④ 三层叠放/批⑤ 拖层跨分隔线、眼睛锁、图层条、检查器图层页)均待窗口(`Lemon/AGENTS.md` 待用户段,2026-11-28 态)。

**DevLog tile 相关条目(标题 + 要点):**
- `2026-11-08-m9-b1-tilemap-data.md`——RLE/.tileset/tilemap 段/StateHash 零漂移。
- `2026-11-09-m9-b3-autotile-47.md`——47 类规则单源 + 落笔 3×3 + 素材入库。
- `2026-11-09-m9-b4-tilepalette.md`——面板解冻 + 五工具 + 笔画 Undo + smoke-tile。
- `2026-11-25-m9-s2-tileset-add-tile-ui.md`——用户发现「tiles[] 只能手改 JSON…易写坏 GUID」,拍板 UI 化;教训「『无 UI = 手改 JSON』的资产面迟早被用户撞上…tiles[] 增删这个最高频操作漏了」;敞口「删除瓦片后续批 + 真人观感走查待用户窗口」。

**手册已登记的易撞坑(Manual 15「常见问题」):**地形不显示(tilset 坏档红字)、网格里没有想要的瓦(「+」添加,组手动瓦保持 0)、擦除没反应(确认活动层/未锁)、进 Play 画不了(设计如此)、怪不绕行(solid/NavGoal 检查)(`docs/Manual/15-tilemap.md:125-134`)。
**文档不一致一处:**`15-tilemap.md:66` 仍写「瓦详情可改 贴图(换精灵)、碰撞(solid)、组(group) 与 **设为空瓦**」,但「设为空瓦」UI 入口已随 M12 ⑤a D-⑤a-6 移除(「empty 键只剩解析兼容、UI 入口移除」`05-Editor.md:245`;代码 `DrawTileDetails` :412-513 已无该控件)——同文件 :131 是新口径。两处自相矛盾。

---

## 7. --smoke-tile 与 --smoke-tilemap 断言覆盖面

**--smoke-tile**(`Editor/App/EditorAppSmokeTile.cpp`,头注 :1-15 + 帧锚 :41-73):
- 夹具:空目录自播种项目,4 张程序化 PNG + 3 瓦 paint.tileset + 2 瓦 small.tileset(越界回落用)+ 空场景;经 TilePalette 新建 20×12 图;真实 ImGui 输入注入。
- 五工具图样:笔刷拖线(f5-15)/矩形(f16-25)/取色(f27-29)/洪水(f30-33)/擦除(f41)。
- 往返一致性:Undo·Redo 场景串逐字节同(f43-46)/存→重开逐字节同(f48-50)/Edit vs Play gameRT 逐位同/ExitPlay 复原逐位同。
- 资产链:solid 翻转 → walkable 翻转(f78-79)/S2 添加瓦+新瓦碰撞(f81-87 段)/组编辑防线(f96)。
- M12 ⑤b 图层 UI 十项:建层(f98-100)/活动层笔刷(f106)/跨层取色切层(f110)/拖序跨分隔线(真实输入注入,f115-117)/复制(f119-121)/删除(f123-125)/锁定挡笔刷(f127-133)/换 tileset 越界回落(f135-139)/Play 只读与眼睛丢弃(f147-149)/无图隐藏(f151-153)。
- 末帧 verdict 行约 20 项裁决(`:600-660`)。

**--smoke-tilemap**(`Editor/App/EditorAppSmokeTilemap.cpp`,头注 :1-19):
- 夹具:schema v3 三层(Ground/Decor/Top,order −32768/−100/10,碰撞开关各异)40×24 cell32 = 6 chunk;三层叠放像素链断言:(2,2) 绿/(3,3) 蓝/(4,4) 橙压 Decor/(10,0) 白墙。
- 断言:f60 Edit 基线捕获;f71 Play 首建流场(nav.rebuilds=1,Decor 非碰撞格可走/Top 格阻挡);f78 Play 捕获与 Edit 逐位同;f82 改 Decor 非碰撞层 → RecomputeWalkableAt=false 且跨摊销窗 rebuilds 仍 =1(f100);f102 改 Top 碰撞格 → collisionEpoch bump,f120 下一窗 rebuilds=2 且该格 walkable 转 0;f128 Stop,f145-146 复原捕获逐位同;f150 裁决。

**覆盖面缺口(推断,非实测):**两夹具均不含 autotile 变体正确性断言(47 类规则由 engine-tests 单测钉,`AutotileRule` + ParseTilesetJson 校验族);smoke-tile 无直线/图案类(不存在故无)。

---

## 8. 扩展点与风险(只分析)

**① 整图瓦片集调色板(一张图按网格展示、按格选瓦)**
- 落点:`TilePalettePanel::DrawTileGrid`(`TilePalettePanel.cpp:311-410`)加「图集模式」视图;数据面要动 `TilesetTile`(`TilesetAsset.h:26-30`)加 sheet/cell 字段;选择写回仍走 `selectedTile`。
- 阻碍:债务 G2——tiles[] 只存独立 sprite guid,无「引用图集某格」概念,先决是切片引用入资产格式与解析校验;缩略图通道按 guid 取整图(`AssetGpuCache.h:45-46`),图集模式下要按 cell 裁 UV,ThumbCache/AssetGpuCache 无此能力;拖拽导入链 `AssetDragPayload` 无 cell 字段(`BuiltInPanels.h:317-328`),「拖图集选格加瓦」交互无处安放。append-only 契约不受影响(网格选瓦只是视图,下标仍追加),这块是四项里数据面代价最大的。

**② 地形笔刷(作者画「地形」,系统自动出过渡瓦)**
- 落点:核心入口**已存在**——`AutotilePaintGroup`(`TilemapAutotile.cpp:140-144`,种子 = maskToTile[255] 满瓦 + 3×3)就是「画地形」语义,未被任何 UI 调用;接法 = TileTool 枚举加 Terrain(`TileBrush.h:17`)+ `ViewportPanels.cpp:339-367` 分发 + 调色板加「按组选」模式(`DrawTileGrid` 组角标已有 `:351-356`)。
- 阻碍:每层单 autotile 组(`Tilemap.h:67-69`)——「地形笔刷」多地形要么一地形一层(层会爆炸),要么扩 maskToTile 成多组多表(资产格式 + 校验 + 派生快照三处动);选择模型 selectedTile 单值,组笔刷要新状态位;47 变体素材离线生成器链不变,作者自制地形仍要凑齐 47 瓦;两地形交界无过渡瓦(§3),地形笔刷解决不了「组间过渡」,要 256 表之外的 group-pair 过渡表,是格式级扩展。

**③ 直线/矩形/填桶/吸管/图案笔刷**
- 直线/矩形/填桶/吸管:**纯逻辑与分发大半已在**——PaintLine/PaintRect/FloodFill/PickTile(`TileBrush.cpp:38-141`),Rect/Flood/Eyedropper 已接 UI;缺的只有「两点直线」工具项(TileTool 加一项 + 分发分支照抄 Rect 的 arm/confirm 态,`ViewportPanels.cpp:354-359,385-399`)与快捷键。边际成本低。
- 图案/随机笔刷:阻碍在选择模型与确定性——selectedTile 单 uint32 要扩成瓦集合;随机采样要过 StateHash/金回放逐位闸(场景串逐字节同是 smoke 断言,`EditorAppSmokeTile.cpp:8`),随机须可播种或落档固定;笔画差分体系(DiffTiles/ApplyTileChanges)天然兼容任意工具,Undo 无碍。
- 共同风险:TileTool 枚举扩项会动 `DrawTools` 的 perRow 折行预算与 smoke 帧锚(帧号硬编码 `:41-73`),回归脚本帧数同步是隐性成本。

**④ 笔画级撤销**
- 现状已是笔画级(§1 步 8):起笔全网格快照 + 收笔差分 + 逐位回写,逐位还原不走 3×3(`TileBrush.h:5-6`)。
- 若指补齐 Undo 范围:真正的洞是 **tileset 资产编辑不入 Undo**(`TilePalettePanel.cpp:4-5`)——加瓦/换贴/改组误操作无法撤销;补法 = WriteTileset 前留资产 JSON 快照入一条 Undo 闭包(UndoStack 是通用闭包栈,`UndoStack.h:20-28`,可承载),风险仅在 Rescan 与场景 ResolveTilemap 的联动重放顺序。
- 若指多笔画合并/无限历史:UndoStack 上限 100 FIFO(`UndoStack.h:16`),无合并 API;瓦片差分记录轻量,扩上限或加「笔画合并窗」是栈级改动,波及实体/结构轨语义。

**横切风险(四项共用):**场景 tiles 存 tiles[] 下标 = 数据协议,任何「删除/重排/插入」都撞 append-only 契约(`TilesetAsset.h:54-59`),必须先做 S2 登记的跨场景引用扫描;G2 不解,①② 的美术管线始终离线;Entity 拾取与瓦片模式共享左键(帧戳 + drag_ 仲裁,`ViewportPanels.cpp:303-323,422`),新工具加进来要继续遵守「Select 让路、panMod 让路」约定,否则回归 smoke-drag/smoke-tile 双链。

---

## 未取证 / 存疑

1. 未运行任何构建/测试/编辑器(只读任务)——smoke 断言要点全部来自代码实读与批文件,非实测输出。
2. dispatch 提到 `docs/Manual/04-*.md` 与 tilemap 相关——实查 `04-components.md` 无 tilemap 命中;tilemap 手册章是 `15-tilemap.md`。所指具体文件未核实(可能记忆偏差)。
3. `AGENTS.md` 状态段为超长单段,「待用户」项内嵌其中;我只摘录了 tilemap 直接相关的 M9/M12 两项,可能存在间接相关项未摘全。
4. `kInstFlipX/Y` 是渲染包级能力;精灵组件层是否已暴露 flip 字段未核实(Q2 文档 §4.2 把「精灵水平翻转接口」列为待核实项 1)。瓦片路径确认无翻转。
5. 05-Editor.md 设计表的「自动瓦片变体预览」(未落地)是被明确裁掉还是仅未排期——ADR-021 D6 文本只裁了椭圆笔刷与五件,变体预览去向无明文。
6. AssetGpuCache::Thumbnail 的具体尺寸(≤160px 口径出自 ThumbCache.h:5;AssetGpuCache thumb 尺寸未读实现)。
7. M9 走查 A 段标注「待执行」→ 是否已有 `acceptance-m9` DevLog 记录未查(`docs/DevLog/` 中无 m9 acceptance 文件名命中,推断未执行,但仅凭文件名)。
