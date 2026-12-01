# M14 批① —— 资产面：整图瓦片集（图集 + 网格参数 → 格 → 切片连号）

Status: **✅ 机器面 2026-12-01**（[收口 DevLog](../../DevLog/2026-12-01-m14-b1-sheet-tilesets.md)：单测 **37,047（+249）** / `--smoke-tile` 31 → 38 项 / 回归 full **54/54**（+`sheet-sample-regen`）/ **l2 rc=0** · bench-survivor 87 · 金回放三档 mismatches=0 / bench-combat-50k 同会话 A/B 零回退 / **G3 实测 48 页 → 1 页** / build-manual rc=0；规模 ≈ 2.33k 行（超出全在测试与生成器，见 DevLog §3）；真人走查 = 用户窗口；**未提交**）。开工记录：用户开工令 + **§5 裁决点 D-①-1..8 按推荐一并追认**（[开工 DevLog](../../DevLog/2026-12-01-m14-b1-kickoff.md)；D-①-9 已于 2026-12-01 拍板）。执行 = **独立 worktree `build/worktrees/m14-b1`**（detached @ `8052cd9`，主树在途 M9 S8 / M13 批②③ 改动不混入，M15 批⑥ 先例）+ 主会话任务书 + `deepseek-implementer`，主会话逐行审核；提交单元 (a)–(d) 见 §8。T0 复核（2026-12-01，worktree HEAD `8052cd9`）：§2 十四行事实与行号全部吻合；一处口径微差 = §3.4「`NewMenu` 三处入口经 `DrawCommandMenuItemById` 调同一 ID」——现状 `NewMenu` 的「新建脚本」是直接 `ImGui::MenuItem` + `app.MenuNewScript()`（`AssetBrowserPanel.cpp:1751-1752`），新命令按 §3.4 走 `DrawCommandMenuItemById`，上下文目录经 `EditorApp::SetCommandContextDir` 预设、`CommandExecute` 取走即清。范围与判据 = [M14.md §2 批①](./M14.md)；设计基准 = [ADR-029](../../ADR/ADR-029-Dual-Grid-Terrain-Layers-And-Sheet-Tilesets.md) D7（地形定义另受 D2 / D4 / D5 约束）；与 M15 的接缝 = [M14.md §7](./M14.md)。

## 1. 目标与范围

**目标**：作者旅程第一步——导入一张图集、填格宽高，得到一个按格显示的瓦片集；可把 4×4 标准布局识别为一条地形定义；此后对瓦片集的每次修改都可撤销。

**范围内**

1. `.tileset` 增量键：`sheet`（图集声明）+ `terrains[]`（地形定义）；schemaVersion 恒 1；`tiles[]` 形状与 append-only 不变。
2. 引擎解析期：图集瓦片集的瓦 → `sliceBase + cell` 切片号（复用既有网格切片机制，见 §2 #3）。
3. 编辑器：「新建瓦片集…」命令 + 模态；调色板按图集列数成网格显示；地形定义区（标准布局识别 + 手动指定角色）；瓦片集编辑进 Undo。
4. 测试：单测 + `--smoke-tile` 扩。
5. 样例：程序化 4×4 圆角图集 + `.tileset`（[N2 = 圆角](../../DevLog/2026-12-01-m14-b0-n2-rounded.md)）。

**不做**：地形层（场景数据 / 显示瓦派生 / 碰撞——批②）；地形面板与地形笔（批③）；切片 margin / spacing / offset、只取部分格、删瓦 / 重排瓦、多图集混合、每码变体 / 权重 / 动画瓦（触发池）；调色板搜索 / 收藏 / 最近使用（触发池）；AnimController 私有 Undo 栈与全局栈的统一；Manual 15 全面重写（批⑥）。

## 2. 现状核对（2026-12-01 三路只读调研 + 总工复核；HEAD `8052cd9`）

| # | 事实 | 佐证 | 处置 |
|---|---|---|---|
| 1 | `.tileset` 解析 / 序列化 / 追加 = `Engine/Assets/TilesetAsset.{h,cpp}` 三个纯函数；`TilesetTile` 只有 `spriteGuid / solid / group`；schemaVersion 恰 1；未知键解析静默忽略、序列化丢弃 | `TilesetAsset.h:3-59`、`.cpp:25-138` | T1 |
| 2 | 瓦 = 一个 Sprite 资产 GUID 的**整图** spriteId；`ResolveTilemap` 只取 `e->spriteId` | `Engine/Assets/PlayCaches.cpp:331-336` | T2 |
| 3 | **「一图按网格切片」机制已存在且全链打通**：`.meta` `importer:{slice:"grid", cell:[w,h], frames:[cols,rows]}` → `sliceBase / sliceCount`，`SliceSpriteId(cell) = sliceBase + cell`（行优先连号）；编辑器 `AssetGpuCache::RegisterSlices`、运行时 `TextureStore::RegisterGridSlices`、包内 `AtlasStore.cpp:49`；写入口 `AssetDatabase::SetGridSlice` | `Engine/Assets/AssetIndex.h:58-95`、`Editor/Assets/AssetDatabase.h:182-183` / `.cpp:1058-1082`、`Engine/Assets/TextureStore.cpp:32-52` | 复用——ADR-029 D7「切片连号（sliceBase + cell）」即此，不另造子矩形机制 |
| 4 | 按格 UV 绘制先例 = 动画面板 `CellImageParams`（切片号 → 缩略图 UV 区间） | `Editor/Panels/AnimationPanel.cpp:124-149` | T4 提炼共享 |
| 5 | 调色板：瓦格 36px、`AddImage(tex, mn, mx)` 整图直贴；「+」= 弹窗表单（下拉选已入库 Sprite / 拖入），**无文件对话框**；类声明在 `BuiltInPanels.h:1068-1120`（无独立 .h） | `Editor/Panels/TilePalettePanel.cpp:311-410` / `517-570` | T4 |
| 6 | 瓦片集编辑（solid / 组 / 换贴 / 加瓦）经 `WriteTileset` 原子写盘 + Rescan + ResolveTilemap，**无 Undo**（M9 D-④f「tileset 编辑不进场景 Undo」）；删瓦从未存在；设空瓦 UI 已于 M12 ⑤a 删除 | `TilePalettePanel.cpp:91-113` / `158-261`、`TilesetAsset.h:54-56` | T5（推翻 D-④f） |
| 7 | 全局 Undo = 通用闭包栈 `UndoStack::Push(Record{name, apply(bool undo)})`；`EditorContext` 四个入栈口全为场景侧；资产级修改进全局栈**无先例**；唯一私有先例 = AnimController `SnapshotStack`（自注「后续统一」）；入栈口 Play 态早退，换场景 / EnterPlay 清栈 | `Editor/Tooling/UndoStack.h:20-46`、`Editor/EditorContext.h:211-233` / `.cpp:1199-1279`、`Editor/SnapshotStack.h:5` | T5 |
| 8 | 无「新建瓦片集」入口；`AssetDatabase` 无通用 `CreateAsset`；新建文本资产先例 = `ValidateAssetName` + `FindByPath` 撞路拒 + `WriteFileAtomic` + `RescanAssets()`（动画集） | `AnimationPanel.cpp:1424-1464`、`Editor/Panels/AssetBrowserPanel.cpp:1748-1759`（`NewMenu` 三处共用） | T3 |
| 9 | 命令表 = 静态 `kCommands[]`（28 条，`static_assert` 钉条数）+ 菜单树数据；「资源」菜单 = 导入 / 重扫 / 清孤儿 / 分隔 / 新建脚本；enabled / action 在 `EditorCommands.cpp` 的 `SameId` 链；单测钉 `cmds.size()==28` 与「资源」菜单行快照 | `Editor/App/CommandTable.cpp:13-54` / `138-144`、`Editor/App/EditorCommands.cpp:83-154`、`tests/engine/EditorTests.cpp:3144` / `3265-3269` | T3 |
| 10 | `.tileset` 进包原文直拷；packager 只对 `tiles[].sprite` 做 hex 定点引用体检；切片几何不入容器、装载期按 `.meta` 重派生；「LAT1 切片可达」已有 `TestAtlasStoreRegister` | `tools/packager/main.cpp:648-651` / `1143-1148`、`Engine/Assets/AtlasBake.h:9-11`、`tests/engine/AssetsTests.cpp:1879-1958` | T1 保持 `tiles[].sprite` = 图集 GUID → packager 零改 |
| 11 | `kMaxSpriteKeys = 64`，键 = 图集 × 混合 × 过滤 × 层，与瓦数无关 | `Engine/Renderer/Renderable.h:99` | 收口实测 G3（多瓦共享一页） |
| 12 | `--smoke-tile` = 编辑器进程内独立裁决链，夹具运行期播种到临时工程（程序化 PNG + `.tileset`），31 项布尔 AND；回归步 `smoke-tile`（full）；gate 映射 `Engine/Assets/*` → assets、`EditorAppSmokeTile.cpp` / `TilePalettePanel.cpp` / `TileBrush.*` → ed-tile | `Editor/App/EditorAppSmokeTile.cpp:122-203` / `625-655`、`tools/editor-regression.sh:689-691`、`tools/gate.sh:123` / `135` / `199` / `212` | T7 / T8 |
| 13 | 单测：`TilemapTests.cpp::TestTilesetParse`（含序列化 roundtrip）为解析直测；**无 `.tileset` 金样本、无逐字节不变测试** | `tests/engine/TilemapTests.cpp:431-620` | T6 |
| 14 | hermetic 纪律：夹具运行期程序化生成；唯一入库生成资产 = `Samples/Assets/autotile-ground/`（`tools/gen-autotile-assets.mjs`，32px，一瓦一 PNG） | [ADR-021](../../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md) D10、`tools/gen-autotile-assets.mjs:14-29` | T7 沿用 |

## 3. 设计定形（落地口径；取舍见 §5）

### 3.1 数据形状（增量键，schemaVersion 不升）

```json
{ "schemaVersion": 1, "name": "grass", "cell": [16, 16],
  "sheet": { "sprite": "<图集 GUID，16 位 hex>" },
  "tiles": [ { "sprite": "<同一图集 GUID>", "solid": false, "group": 0 }, "…共 cols×rows 项" ],
  "terrains": [
    { "id": 1, "name": "grass", "level": 2, "blocking": false,
      "tiles": [12, 15, 8, 9, 0, 11, 14, 7, 13, 4, 1, 10, 3, 2, 5, 6] }
  ] }
```

- `sheet` 缺省 = 旧行为（瓦 = 整图）；增量键是最省事的写法，**不构成兼容承诺**（D-①-9）。出现时：`tiles[i].sprite` 必须全部等于 `sheet.sprite`（否则拒载 `tileset: sheet/tiles sprite mismatch`）；瓦 i ≡ 图集第 i 格（行优先）；`tiles.size() ≤ 图集 sliceCount` 的值域校验落 `ResolveTilemap`（解析期不读 `.meta`）：`i ≥ sliceCount` → 该瓦 spriteId = 0 + `danglingSprites++`，走既有悬空降级。
- 网格参数（cell / frames）**单一真源 = 图集 `.meta` 的 `importer.slice`**，`.tileset` 不重复存。`.tileset.cell` 与图集切片不等（手改档）→ WARN 不拒载（渲染按既有 `tm->cell / spr.widthPx` 缩放，`SceneExtractor.cpp:172-191`）。
- `terrains[]`（可选）：`id` ≥ 1 且集内唯一（**0 保留 = 未设置**，供批② 地形层缺省值）；`level` 无符号（地形栈等级，ADR-029 D2）；`blocking` bool 缺省 false（D5）；`tiles` 恰 16 项、每项 < `tiles.size()`，**下标 = 四角编码**（bit0 左上 / bit1 右上 / bit2 左下 / bit3 右下，D7）。每码变体不做，键形状留扩展余地。
- 未知键：沿用「解析忽略、回写丢弃」——手写扩展会被编辑器写回抹掉，属已知限制，记入 06 落地注（场景档 `layers[]` 未知键的处理属批②，另核）。

### 3.2 标准布局映射（纯函数，T1）

TileMapDual 'Standard'，坐标 (x = 列, y = 行)：空瓦 (0,3)、满瓦 (2,1)。码 → (行, 列)：

| 码 | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13 | 14 | 15 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| (行,列) | (3,0) | (3,3) | (2,0) | (2,1) | (0,0) | (2,3) | (3,2) | (1,3) | (3,1) | (1,0) | (0,1) | (2,2) | (0,3) | (0,2) | (1,1) | (1,2) |

格号 = `base + 行 × cols + 列`（`base` = 4×4 块左上格；4×4 整图时 `base = 0`，上例 `tiles` 即此结果）。

### 3.3 引擎解析期（T2）

`ResolveTilemap`：`ts.hasSheet` 时对图集条目取一次 `FindSprite(sheet.sprite)`，逐瓦 `tileSpriteIds[i] = e->SliceSpriteId(i)`；非图集路径逐字不变。运行时 `GameEntry.cpp:393-396` 与编辑器 `EditorContext.cpp:623-639` 的 `FindSprite` 已带切片字段，零改；`SceneExtractor` / packager / SDK vtable 零改。

### 3.4 编辑器（T3 入口 · T4 调色板 · T5 Undo）

**T3 新建入口**

- 命令 `assets.new_tileset`（文案键 `menu.new_tileset` / `_tooltip`，`KeyGate::None`）：挂「资源」菜单「新建脚本…」之后；`CommandEnabled` = 工程已开且非 Play；`CommandExecute` = 打开模态，接受可选上下文目录（ADR-031 D3）。`NewMenu` 三处入口经 `DrawCommandMenuItemById` 调同一 ID。
- 模态（`EditorAppChrome.cpp` `BuildPickersAndModals`，UIDoc 模态同款）：名称（默认 = 图集文件名）· 图集（下拉 `type == Sprite` + 拖入 `LemonAsset`，同 `DrawAddTileForm`）· 格宽 / 格高（[1,256]，默认 16；图集已切片则只读显示，见 D-①-8）· ☐「识别为标准 16 瓦布局」（仅 `cols == 4 && rows == 4` 可勾）· 创建。
- 创建动作 `EditorApp::CreateTileset`（探针 `CreateTilesetForTest`）：名称校验 + 撞路拒 → 图集未切片则 `SetGridSlice(sheet, cw, ch, W / cw, H / ch)`（须整除，否则报错）→ 组 `TilesetData`（`sheet` + `cols × rows` 瓦；勾选识别时 + `terrains[0]`）→ `SerializeTilesetJson` → `WriteFileAtomic(<dir>/<name>.tileset)` → `RescanAssets()` → `OpenTilePaletteEditor(guid)`。

**T4 调色板**

- `CellImageParams` 提炼为共享助手（`Editor/Tooling/CellImage.{h,cpp}`），动画面板改调共享版（纯搬移）。
- `hasSheet` 时：列数 = 图集 `gridCols`（调色板形状 = 图集形状），每格经共享助手取 UV 绘制；点格 → `tb.selectedTile = i`（即「选格成瓦」= 选中格为当前笔刷瓦）；**不显示「+」尾格**（追加 = 改图集 frames，非本批）；「换贴图」隐藏（贴图由格决定）。非图集瓦片集维持现状（零变化）。
- 地形定义区（面板内「地形」折叠组，仅 `hasSheet` 显示）：地形列表（名称 / 等级 / 阻挡 / 16 码缩略）· 添加 / 删除地形 · 「识别为标准布局」（起点格，默认 0；要求块在图内）· 手动指定 = 点角色槽 → 进入选格态 → 点调色板某格即赋值。写入全部经 T5。

**T5 Undo（资产轨）**

- `EditorContext::PushTilesetUndo(name, tilesetGuid, beforeJson, afterJson)`：Play 态早退同四轨；闭包捕获 guid + 两份 JSON，`apply(undo)` = 写回对应 JSON（`WriteFileAtomic`）+ `RescanAssets()` + `ResolveTilemap(ActiveScene())`；面板 `loadedHash_` 以文件 hash 为键，Rescan 后自然失效重读。
- 调用点：`SetTileSolid` / `SetTileGroup` / `SetTileSprite` / `AddTile` 与本批新增的地形增删改，统一收敛为「写前快照 → 改 → 写 → 入栈」。
- 语义：撤销 = 文件回到旧内容并落盘（资产级仍「写入即落盘」，不置场景 dirty）；换场景 / EnterPlay 清栈时资产记录随之丢弃（文件已是最新，只失去撤销入口）。推翻 [M9 S2 D-④f](../M9/2026-11-25-s2-tileset-add-tile-ui.md)，走修订注记。

## 4. 文件级分解

| 任务 | 文件 | 内容 |
|---|---|---|
| T1 格式 | `Engine/Assets/TilesetAsset.h` / `.cpp` | `TilesetData` 增 `hasSheet / sheetGuid` 与 `terrains`（`TilesetTerrain{id, name, level, blocking, tiles[16]}`）；解析校验族（§3.1）；序列化在 `autotile` 之后追加 `sheet` / `terrains`（缺省不写）；`StandardLayoutRC(code)` 与 `StandardLayoutCell(code, cols, base)` 纯函数；`AppendTile` 对图集瓦片集校验 sprite == sheet |
| T2 解析期 | `Engine/Assets/PlayCaches.cpp` | `ResolveTilemap` 图集分支 + cell 不等 WARN |
| T3 入口 | `Editor/App/CommandTable.cpp` · `EditorCommands.cpp` · `EditorApp.h` / `EditorAppActions.cpp` / `EditorAppChrome.cpp` · `Editor/Panels/AssetBrowserPanel.cpp` | 命令行 + `static_assert` 28 → 29 + `kAssetsMenu` 节点；`CommandEnabled` / `CommandExecute` 两分支；模态 + `CreateTileset` + 探针；`NewMenu` 一项 |
| T4 调色板 | `Editor/Tooling/CellImage.h` / `.cpp`（新）· `Editor/Panels/AnimationPanel.cpp` · `Editor/Panels/TilePalettePanel.cpp` · `Editor/Panels/BuiltInPanels.h` · `Editor/CMakeLists.txt` | 共享助手搬移；图集网格显示；地形定义区 + 探针 |
| T5 Undo | `Editor/EditorContext.h` / `.cpp` · `TilePalettePanel.cpp` | `PushTilesetUndo` + 五处调用点收敛 |
| T6 单测 | `tests/engine/TilemapTests.cpp` · `AssetsTests.cpp` · `EditorTests.cpp` | `TestTilesetSheetParse`（解析 / 校验族 / roundtrip / 缺省不写键）· `TestStandardLayoutMapping`（§3.2 表 + 公式 + 逆映射唯一）· `TestTilemapResolveSheet`（`SliceSpriteId(i)` / 越界悬空 / cell 不等 WARN / 非图集路径行为不变）· `TestAtlasStoreSheetTileset`（LAT1：烘焙含图集瓦片集的工程 → 切片号 `IsValidSprite` 且 UV 在条目矩形内）· 命令表 29 条 + 「资源」菜单行快照 + `CreateTilesetForTest` 落盘可解析 |
| T7 样例与冒烟 | `tools/gen-sheet-tileset.mjs`（新）· `Samples/Assets/sheet-grass/`（新）· `Editor/App/EditorAppSmokeTile.cpp` · `tools/gate.sh` | 4×4 圆角图集（16px；复刻 [spike](../../Reports/2026-11-28-dual-grid-spike.md) §2 第 6–7 条：半径半格、4×4 超采样覆盖率 alpha、1px 描边）+ `.tileset`（`sheet` + 16 瓦 + `terrains[0]`）+ `.meta`（确定性 GUID 段，避开或登记 guid-lint R5）；`--check` 逐字节。冒烟夹具增程序化 4×4 图集（纯色格，不用样例），裁决串并入 7 项：① 创建落盘含 `sheet` ② 面板列数 == 4 ③ 选格 → `selectedTile` ④ 画一格 → `tileSpriteIds[k] == SliceSpriteId(k)` ⑤ 识别 → `terrains[0].tiles == 期望表` ⑥ 改 solid → Undo → 文件字节回到写前 ⑦ 旧路径 31 项全绿。gate `classify()` 为新文件加规则（`EditorAppTileset*` / `CellImage.*` → ed-tile；生成器与样例目录 → unit） |
| T8 文案与文档 | `Editor/Strings/{en,zh-CN}/chrome.json` · `panels.json` · `docs/EditorUI/text-parity-chrome.md` / `text-parity-ui.md`（`tilemap.*` 键登记处） · `docs/EngineDesign/06-Asset-Pipeline-Out-of-Box.md` · `05-Editor.md` · `docs/Manual/15-tilemap.md` · `03-editor.md` | 约 20–25 键双语同批；对照表登记；06 / 05 落地注；M9 S2 D-④f 修订注记；Manual 15 增「从图集新建瓦片集」小节 + Manual 03 菜单条目（全面重写留批⑥） |

## 5. 裁决点（**D-①-1..8 已追认 2026-12-01**——用户随开工令「按推荐一并追认」，零翻案；D-①-9 用户同日拍板）

| 编号 | 决策 | 推荐 | 备选与代价 |
|---|---|---|---|
| D-①-1 | 瓦引用图集格的存法 | **瓦片集级 `sheet:{sprite}`，瓦 i ≡ 第 i 格**；`tiles[].sprite` 仍写图集 GUID（packager 引用体检零改） | 每瓦加 `cell` 字段：可跳格 / 多图集，但破坏「切片连号」与 append-only 的简单性，packager 要改 |
| D-①-2 | 网格参数放哪 | **单一真源 = 图集 `.meta`**，`.tileset` 不重复存 | `.tileset` 自存 cell / frames：两处真源会漂 |
| D-①-3 | 地形定义形状 | `{id ≥ 1, name, level, blocking, tiles[16]}`，下标 = 四角编码；id 0 保留 = 未设置 | 只存「起点格 + 布局名」：非标准布局仍要展开，运行期还得算 |
| D-①-4 | 识别口径 | **位置映射 + 两项体检（空格全透明、满格全不透明）**；体检不过提示转手动 | 纯位置映射：放错图也「成功」 |
| D-①-5 | Undo 轨 | **全局栈新增资产轨**，推翻 M9 D-④f | 面板私有 `SnapshotStack`：焦点不在面板时 Ctrl+Z 无效，与现状「瓦片集编辑无 Undo」的痛点不符 |
| D-①-6 | 入口落位 | 命令 `assets.new_tileset`：「资源」菜单 + `NewMenu` 三处同 ID | 只进 `NewMenu`：违背 ADR-031 单一真源 |
| D-①-7 | 样例素材观感 | 程序化 4×4 圆角，复刻 spike（覆盖率 alpha + 描边），16px，入库并 `--check` | 硬边圆弧：更「像素画」，但不是用户确认过的那一版观感 |
| D-①-8 | 图集已切片时 | 模态只读沿用既有网格（改既有切片会烧动画的切片块） | 允许修改：需先做引用扫描，归触发池 |
| D-①-9 | 旧档兼容 | **不承诺**（用户 2026-12-01 已拍板）：不做逐位不变 / 零漂移类验证与迁移；格式变更时仓内样例 / demo / 模板随批重生成；`tiles[]` append-only（运行期不变量）与金回放纪律不变 | — |

## 6. 验收判据映射（[M14.md §2](./M14.md) 批① 行）

| 判据 | 载体 |
|---|---|
| 单测：解析 / 校验 | `TestTilesetSheetParse` |
| LAT1 切片可达 | `TestAtlasStoreSheetTileset` + 冒烟 ④ |
| `--smoke-tile`：导入图集 → 调色板按格显示 → 选格成瓦 | 冒烟 ①–④ |
| 标准 16 瓦布局自动识别建地形定义 | 冒烟 ⑤ + `TestStandardLayoutMapping` |
| 瓦片集编辑进 Undo | 冒烟 ⑥ |
| 打包回归 | 既有 `pkg-*` 回归步（packager 代码零改） |
| 门禁 | l0 每任务；l1 取 assets / serial / ed-tile / ed-i18n + script 档金回放；l2 批收口；金回放三档零重录（本批不触 StateHash / ECS）；bench-combat-50k 不回退（对照 M12 批⑥ 85 / 82 fps） |
| G3 复核 | 收口实测：样例工程由 48 页并到 1 页，记 DevLog，[M14.md §5](./M14.md) G3 行勾销或改口 |

> **2026-12-01 对账：全部 ✅**（[收口 DevLog §2](../../DevLog/2026-12-01-m14-b1-sheet-tilesets.md)）。与判据载体的出入：T6「`CreateTilesetForTest` 落盘可解析」单测不可落（`EditorTests` 只链 `lemon-editor-core`）→ 由冒烟 ① 承担，纯函数部分另加 `TestStandardTerrainHelpers`；G3 实测 **48 页 → 1 页**（dev 态一 PNG 一页 → 每图集一页）。

## 7. 不变量与风险

- 旧档：**不承诺兼容**（用户 2026-12-01，D-①-9）——增量键让旧 `.tileset` 照常可读，但不做逐位不变验证；仓内样例 / demo / 模板如受格式变更影响随批重生成；金回放零重录（本批不触 StateHash / ECS）。
- `tiles[]` append-only 不变；删瓦仍不支持（M15 登记稿 R28 留触发池）；R29（热重导重解析）由「网格参数真源在 `.meta`、切片按参数派生」消解——开批时手测确认后从触发池勾销。
- Engine 侧改动面 = `TilesetAsset.{h,cpp}` + `PlayCaches.cpp` 一处分支；渲染 / 打包 / SDK vtable 零改。
- 编辑器：字面色零新增（theme lint 把门）；面板集不增（地形定义区在 TilePalette 内）；令牌跟随（ADR-030 D-④）。
- 风险 1：`SetGridSlice` 改 frames 会烧旧切片块——本批只对「此前未切片」的图集调用，已切片图集只读（D-①-8）。
- 风险 2：资产轨与场景轨交错——记录各自带前后 JSON、自洽，顺序由栈保证；换场景清栈属已知限制。
- 风险 3：`EditorTests` 钉死命令 28 条与菜单行快照——同批改单测（ADR-031 既定流程）。
- 砍单顺序（超限从前往后砍）：样例生成器 → 手动指定角色（降为只做标准布局识别）→ 地形定义区（降为只落格式，编辑 UI 并批③）→ 新建入口（降为脚本生成 + 手写档）。
- 规模预估：Engine ≈ 250 行；Editor ≈ 900–1100 行；测试 / 冒烟 ≈ 500 行；工具 / 夹具 / 文案 ≈ 250 行——合计 ≈ 1.9–2.1k 行，贴 M 批上限，超限按砍单顺序拆。

## 8. 执行方式（**2026-12-01 开工：走独立 worktree `build/worktrees/m14-b1`**，detached @ `8052cd9`，构建树 `build/worktrees/m14-b1/build/mac`；批收口后由主会话以 `git diff` 形式拷回主树——`EditorApp.h` 等与 M9 S8 在途改动重叠的文件按 3-way 应用，不整文件覆盖）

- 前置：~~工作区在途批（M9 S8 / M13 批②③ 未提交）已落地，或~~本批走独立 worktree（M15 批⑥ 先例）✅；不与另一会话同时动 `Editor/Panels/` 同一文件。
- 提交单元（提交由用户下令）：(a) Engine 格式 + 解析 + 单测；(b) 新建入口 + 模态；(c) 调色板按格显示 + 地形定义区 + Undo；(d) 样例 + 冒烟 + 文案 + 文档。
- 子智能体：任务书到文件 / 行级后可下发 `deepseek-implementer` / `flash-implementer`（主会话审核）；评审不委派。
- 门禁：每段 l0；段 (a) 后 l1 带 script 档金回放；批收口 l2。
- §2 行号以 HEAD `8052cd9` 为准；开工日 T0 复核一次（在途批可能移动行号），以函数名定位为准。
