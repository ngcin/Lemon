# M14 批① 收口：整图瓦片集（机器面 ✅）

- 日期：2026-12-01（开工 [DevLog](./2026-12-01-m14-b1-kickoff.md) 同日；[批文件](../Plans/M14/2026-12-01-b1-sheet-tilesets.md)）
- 结论先行：**批① 机器面 ✅**——`.tileset` 整图瓦片集（`sheet` + `terrains` 增量键）+ 解析期切片连号 + 「新建瓦片集…」命令与模态 + 调色板按格显示 + 地形定义区（标准布局识别 / 手动指定）+ 瓦片集编辑进全局 Undo 资产轨 + 样例与冒烟。独立 worktree `build/worktrees/m14-b1`（detached @ `8052cd9`）执行，主会话任务书 + `deepseek-implementer` 四段串行，主会话逐行审核；**未提交**（待用户令）。
- 门禁（worktree）：单测 **37,047**（36,798 + **249**：a +158 / b +65 / c +10 / d +16；绊线 36,300 未动）· ctest 4/4 · script-tests 2,157 持平 · check_alignment 743/743 · **gate l2 = ci-daily rc=0：回归 full 54/54（53 → +`sheet-sample-regen`）· bench-survivor 87 fps（≥65）· bench-lights 164（软门禁 55）· bench-td-flow 0.039 / 0.041 ms · 金回放三档 mismatches=0（零重录）** · `--smoke-tile` 31 → **38 项**全绿 · build-manual rc=0（17 页）。

## 1. 落地清单（按提交单元）

| 单元 | 内容 | 文件 |
|---|---|---|
| (a) Engine 格式 + 解析 | `TilesetData` 增 `hasSheet / sheetGuid / terrains`（`TilesetTerrain{id,name,level,blocking,tiles[16]}`）；解析校验族 14 条文案；序列化在 autotile 后追加、缺省不写键；`AppendTile` 图集一致性；`StandardLayoutRC / StandardLayoutCell`、`MakeStandardTerrain`、`SheetLayoutCheck / CheckStandardLayout`（D-①-4 两项体检）纯函数；`ResolveTilemap` 图集分支（`FindSprite` 只调一次 → `SliceSpriteId(i)`；`id==0` 计悬空；cell 不等只 WARN），非图集路径循环体逐字未动 | `Engine/Assets/TilesetAsset.{h,cpp}` · `PlayCaches.cpp` |
| (b) 新建入口 + 模态 | 命令 `assets.new_tileset`（命令表 29 条；「资源」菜单 + `NewMenu` 三处同 ID；落点经 `SetCommandContextDir` → `CommandExecute` 取走即清）；模态（名称跟随图集文件名 / Sprite 下拉 + 拖入 / 格宽高、已切片只读 / 识别仅 4×4 可勾）；`EditorApp::CreateTileset` 全流程 | `CommandTable.{h,cpp}` · `EditorCommands.cpp` · `EditorApp.{h,cpp}` · `EditorAppActions.cpp` · `EditorAppChrome.cpp` · `AssetBrowserPanel.cpp` · `chrome.json` 25 键 |
| (c) 调色板 + 地形区 + Undo | `Tooling/CellImage.{h,cpp}`（自 AnimationPanel 提炼，三处调用点零改）；图集模式列数 = `gridCols`、隐藏「+」尾格与「换贴图」、`tile.cell.N` testhook；地形折叠组（增删 / 名称·等级·阻挡 / 16 码槽点选进选格态 → 点格赋值 / 识别起点格 + 体检）；`EditorContext::PushTilesetUndo` + `SetAssetRescanHook`（EditorApp 构造装 `RescanAssets`）；`WriteTileset(…, undoName, …)` 统一「写前快照 → 写 → 入栈」，不置 dirty | `CellImage.{h,cpp}` · `Editor/CMakeLists.txt` · `AnimationPanel.cpp` · `EditorContext.{h,cpp}` · `EditorApp.cpp` · `BuiltInPanels.h` · `TilePalettePanel.cpp` · `panels.json` 15 键 |
| (d) 样例 + 冒烟 + 回归 | `tools/gen-sheet-tileset.mjs` → `Samples/Assets/sheet-grass/`（64×64 圆角 4×4 + 切片 `.meta` + 规范形 `.tileset` + README，`--check` 逐字节 + 三条自检）；`--smoke-tile` 扩 7 项（裁决帧 160 → 180，回归 `--frames` 200 → 220）；回归新步 `sheet-sample-regen`；gate 映射（`CellImage.*` → ed-tile；生成器 / 样例目录 → unit） | 生成器 + 样例 5 件 · `EditorAppSmokeTile.cpp` · `EditorApp.h` · `editor-regression.sh` · `gate.sh` |

单测新增 7 个：`TestTilesetSheetParse`(24) · `TestStandardLayoutMapping`(7) · `TestTilemapResolveSheet`(7) · `TestAtlasStoreSheetTileset`(120，LAT1 切片可达) · `TestStandardTerrainHelpers`(37) · `TestTilesetUndoTrack`(10，资产轨) · `TestSheetGrassSampleAsset`(16，含规范形钉板)；`TestMenuCommandTable` 29 条 + 「资源」菜单行快照（+28 两两对拍）。

## 2. 验收判据对账（批文件 §6）

| 判据 | 结果 |
|---|---|
| 单测：解析 / 校验 | ✅ `TestTilesetSheetParse`（14 条校验文案逐字钉板 + roundtrip + 缺省不写键 + AppendTile） |
| LAT1 切片可达 | ✅ `TestAtlasStoreSheetTileset` + 冒烟 ④（`tileSpriteIds[5] == SliceSpriteId(5)`，16 格逐格 UV 在条目矩形内） |
| `--smoke-tile`：导入图集 → 调色板按格显示 → 选格成瓦 | ✅ 冒烟 ①②③（真实点击注入 `tile.cell.5` → `selectedTile == 5`） |
| 标准 16 瓦布局自动识别建地形定义 | ✅ 冒烟 ⑤ + `TestStandardLayoutMapping` + 样例单测体检 |
| 瓦片集编辑进 Undo | ✅ 冒烟 ⑥（solid 翻转 → Undo 文件字节回到写前 → Redo 回到写后）+ `TestTilesetUndoTrack` |
| 打包回归 | ✅ `pkg-*` 五步 + nsi-template 全绿（packager 代码零改） |
| 门禁 | ✅ 每段 l0 / (a) l1 28/28 + script 金回放 / (c) 后 full 53/53 / **l2 rc=0** |
| 金回放三档零重录 | ✅ sim-st / sim-mt / script mismatches=0 |
| bench-combat-50k 不回退 | ✅ 同会话 A/B（CombatL `LEMON_COMBAT_ACTIVE=50000 --bench-scene --frames 1800`）：**A = 主树二进制（HEAD + 在途 M9 S8，无 M14）16.75 / 16.81 ms（60 / 59 fps）vs B = M14 批① 16.69 / 16.70 ms（60 / 60 fps）**——零回退。绝对值踩 08 的 ≤16.7ms / ≥60fps 门 = 本机负载（测量期 load 4.4 → 11.5），与 M12 批⑥ 的 85 fps 属跨会话读数不可比 |
| G3 复核 | ✅ **实测 48 页 → 1 页**：同一 worktree 二进制开两个临时工程，autotile-ground（48 张 PNG）日志 48 条「资产导入」；sheet-grass（1 张 PNG）1 条 + 「切片登记：4×4 格 16 px → 105..120（槽 3）」。dev 态一 PNG 一页（`AssetGpuCache.cpp:157`）在整图瓦片集下收敛为每图集一页——[M14.md §5](../Plans/M14/M14.md) G3 行勾销 |

## 3. 规模

跟踪文件 +1,935 / −118，加新文件（`CellImage.{h,cpp}` 55 行、生成器 340 行）：合计 ≈ **2.33k 行**，比预估上限 2.1k 多 ≈ 10%。拆开看：Engine 200（预估 250 ✓）、Editor ≈ 1,150（预估 900–1100，上沿）、文案 40 键、**测试 624（预估 500）、生成器 + 脚本 357（预估 250）**——超出全在防线代码（单测 / 生成器），功能面未扩；砍单顺序未触发。

## 4. 实施记录（与批文件的偏差、任务书纠错、坑）

1. **任务书抄写错 ×2（执行者按代码事实纠正，已核）**：① 段 (a) 我把批文件「满瓦 (2,1)」（x=列,y=行）误抄成 `StandardLayoutRC(15) == (行2,列1)`，正确 = (行 1, 列 2)；② 段 (d) 码 8 瓦坐标写成「第 1 行第 3 列」，正确 = (行 3, 列 1)；执行者改用 `StandardLayoutCell` 反解。
2. **批文件 T6「`CreateTilesetForTest` 落盘可解析」单测不可落**：`EditorTests` 只链 `lemon-editor-core`，无 `EditorApp`。改为：落盘断言由冒烟 ① 承担；可单测的纯函数部分（`MakeStandardTerrain` / `CheckStandardLayout`）另加 `TestStandardTerrainHelpers` 钉板。
3. **`NewMenu` 口径微差**（T0 复核）：现状「新建脚本」并未走 `DrawCommandMenuItemById`；新命令按批文件 §3.4 走命令行渲染，上下文目录经 `EditorApp::SetCommandContextDir` 预设、`CommandExecute` 取走即清（ADR-031 D3 单一真源不破）。
4. **冒烟帧序**：`TilePalettePanel::OnGui` 仅在场景已有 tilemap 时画调色板格，故建图前移到创建同帧（f155），f157 列数 / f159 真实点击才走得到 UI。
5. **圆角规则**：不是「集合限一律取四分之一圆」（满瓦中心会留洞、D-①-4 满格体检过不了），而是按邻象限：集合限「任一邻象限同置位 = 整象限，否则取圆盘」；未置位象限「两侧邻象限都置位 = 补角月牙」。复刻 spike §2.6 的 7 类码形态，生成器自检三条（空瓦全透明 / 满瓦全不透明 / 四外角瓦拼合 = 实心圆、面积 ≈ 0.785·T²·255、圆心 3px 无空腔）。
6. **Undo before 取原始文件文本**（`EnsureTileset` 读到的 `loadedText_`）而非重序列化：冒烟 ⑥「文件字节回到写前」靠它；`WriteTileset` 写后同步 `loadedText_ = afterText`（同帧连续写的 before 不偏旧）。
7. **`EditorContext` 不认识 `EditorApp`**：Undo 闭包写盘后要 Rescan 才能让面板缓存键（文件 hash）失效——加 `SetAssetRescanHook`（先例 = `SetEditorAssetHooks` 那种「EditorApp 装钩子进下层」）。
8. **nlohmann 默认按键名字典序输出**：`terrains` 项落盘键序 `blocking/id/level/name/tiles`，与批文件 §3.1 的书写顺序不同；既有序列化器同口径，D-①-9 下不构成问题。生成器按字典序产出，单测钉 `SerializeTilesetJson(d) + "\n" == 文件原文`（编辑器回写零漂移）。
9. **smoke-tile 首跑 `pickCross=0`**（段 (c) 后执行者首跑）：隔离复跑 3/3 + 后续 2 次全绿，是 M12 批④ 已登记的注入抖动位（`跨层取色`），非本批引入（本批未动 SceneView 取色路径）。
10. **gate l1 判 full**：(c) 改动面含未入表路径（`Editor/Tooling/CellImage.*`）→ 不裁步 = full 53/53；(d) 补映射后 `--dry-run` 验证：生成器 / 样例 / `CellImage.cpp` / `TilemapTests.cpp` → unit + ed-tile → `sheet-sample-regen smoke-tile smoke-tilemap`。
11. **worktree 全新 configure 必带 `CPM_SOURCE_CACHE=~/.cache/Lemon-CPM`**（m7c 批⑥c 旧坑复现：在线 clone nlohmann_json 挂代理；杀掉重配 49.8s 过）。
12. **text-parity 对照表**：本批 40 键（chrome 25 + panels 15）已登记进「保留」段（影子目录核对：40 键全部归类、无一进 FAIL 列表）；检查器整体仍红 = **批⑭⑮欠账**（26 个 chrome 键 + 1 viewport 键未归类、12 个陈旧键、统计表），不在门禁内，WIP 已记「建议单开清账批」。`tilemap.*` 既有 49 键的术语统一按对照表观察项留批③。
13. **`tilemap.terrain_default_name_fmt` 地形默认名按创建时语言落盘**，切语言不改名（与图层默认名 `Decor` 同口径）。
14. **地形 id 溢出**（`UINT32_MAX`）复用 `tilemap.err_add_cap` 文案——实际不可达，记录而已。

## 5. 待用户

- **M14 批① 真人走查**（[user-windows.md](../Agents/user-windows.md) 新条目）：新建入口 / 模态 / 调色板按格 / 地形定义区 / Undo / 非图集瓦片集不变 / zh·en × 四档缩放。
- **提交指令**：批收口后由主会话拷回主树（`EditorApp.cpp/.h` 与在途 M9 S8 重叠 → 三方合并；其余直拷），提交单元 (a)(b)(c)(d) 按批文件 §8；`EditorApp.cpp/.h` 两文件提交时与 M9 S8 按块分离。
