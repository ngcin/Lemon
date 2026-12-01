# M9 段后支持批 S2 —— TilePalette 瓦片类型管理 UI 化（添加瓦片 / 换贴图 / 组编辑）批文件

Status: done ✅ 2026-11-25（机器面全绿；真人观感走查 = 用户窗口）——事件流水见 [DevLog](../../DevLog/2026-11-25-m9-s2-tileset-add-tile-ui.md)。

> 立项依据：用户 2026-11-25 拍板「往 tileset 添加瓦片类型要做成 UI 操作，改配置文件更容易出问题」。此前 `tiles[]` 添加/换贴/改组只能手改 JSON——绕过校验与 Rescan 链、易写坏 GUID。用户同日两裁决：**本批不做删除**（append-only）；**换贴图 + group 编辑一并交付**（三者共用选精灵控件，边际成本低）。

## 0. 设计根基（append-only 契约）

场景 tilemap 的 `tiles[]` 存的是 tileset `tiles[]` **下标**——中段插入/删除会让所有已有地图的瓦片号整体移位、静默改坏地图。故：

- **添加 = 只追加尾部**（`kTilesetMaxTiles` 4096 上限），入口 = 网格「+」尾格 popup 表单 / AssetBrowser 拖 sprite 入网格快速追加。
- **换贴图 = 只改 `spriteGuid` 不动下标**（安全）。
- **删除不做**：须先跨场景引用扫描 + 拒删保护，登记独立后续批。
- **自动瓦 47 变体表（maskToTile）编辑不做**：继续走 `tools/gen-autotile-assets.mjs` 生成器。
- 同 sprite 多瓦**合法不查重**（透明碰撞瓦用例：同一张透明 PNG 配「可走/墙」两种瓦类型）。

## 1. 交付面

1. **Engine 纯逻辑**（可单测，零 ImGui）：`assets::AppendTile(TilesetData&, const TilesetTile&, std::string* err)`（`Engine/Assets/TilesetAsset.h/.cpp`）——guid 非零 + 4096 上限校验，尾部追加，失败置 err 不改数据。
2. **面板三操作**（`Editor/Panels/TilePalettePanel.cpp`，全部照 `SetTileSolid` 模板：Play 只读 guard → `EnsureTileset` → 拷贝 `data_` → mutation → 复用单点 `WriteTileset`（SerializeTilesetJson + 原子写 + Rescan + ResolveTilemap））：
   - `AddTile`：成功后 `TileBrush().selectedTile` 定位新瓦，落笔立即可用；
   - `SetTileGroup`：两道落盘前防线——①自动瓦映射表引用的瓦拒移出组（防下轮解析失败死档）②空瓦拒入自动瓦组（`SetEmptyTile` 同款互斥）；
   - `SetTileSprite`：guid 相同短路，写盘延迟到 `EndCombo` 之后（`WriteTileset→Rescan` 会在遍历 `Entries()` 中途重排容器——迭代器失效防线）。
3. **UI**：网格「+」尾格（36px 同款几何 + 拖放目标；Play 中禁用）→ popup 表单（精灵下拉 + 拖入 + solid 勾选 + group DragInt，交互照 `InspectorPanel::DrawSpriteSlot` 约定）；瓦详情区增贴图槽（28×28 缩略图 + 下拉 + 拖入 = 换贴图）与组 DragInt。下拉列表 relPath 标签（防同名文件撞 ImGui ID）。
4. **i18n**：zh-CN/en 各 +7 key（`add_title/add_btn/pick_sprite/err_nosprite/err_add_cap/group/err_group_autotile`），`check_alignment.py` 全绿（799 → **806** 双侧；代码消费键 589/589）。

## 2. 防线（事故结案铁律）

- **单测**（`tests/engine/TilemapTests.cpp` TestTilesetParse）：AppendTile 族 6 断言——尾部追加字段保真 / 追加后 serialize roundtrip / guid=0 拒 / !ok 拒 / 4096 上限拒 / null err 容忍。
- **smoke-tile 扩段**（f81–f87，裁决帧 95 不动 → **帧预算与回归脚本帧数零变更**；全走面板 UI 同路径）：`addOk`（append 落盘 + 文件含新 guid + 选中切换）→ `groupOk`（5→0 双向回写，tileGroups 快照同步）→ `spriteOk`（换贴后 tileSpriteIds 与 ground 同槽）→ `newSolidOk`（新瓦 solid 翻转）。夹具 +1 张程序化 PNG（extra.png，guid `7e6b...0d`）。verdict 行 15 → 19 项。
- 回归脚本 smoke-tile 步描述同步（`--frames 140` 不变）。

## 3. 不做（边界）

- 删除瓦片 / 中段插入 / 重排（append-only 契约；删除归后续批）。
- maskToTile 自动瓦表 UI 编辑（生成器路线维持）。
- tileset 编辑不进场景 Undo（资产级写盘，与 solid/empty 现行口径一致，D-④f）。**〔2026-12-01 修订：M14 批① 裁决点 D-①-5 推翻本条——瓦片集编辑经 `EditorContext::PushTilesetUndo` 进全局 Undo 资产轨（文件文本前后快照，不置场景 dirty）；[M14 批文件](../M14/2026-12-01-b1-sheet-tilesets.md)〕**

## 4. 门禁与实测

- 构建：增量零新增警告（lemon-tests 链接 ld duplicate-libraries 提示 = 既有链接面噪声）。
- i18n：`check_alignment.py` 全绿（13 模块对齐 + 代码消费键 589/589 有定义；panels 51 → **58** 双侧）。
- engine-tests：**35,926 checks OK**（绊线 35,800 之上；+AppendTile 族 6 断言）/ ctest **4/4**。
- smoke-tile 单独复跑：19/19 全绿 `=> PASS`（seed/brush/rect/pick/flood/erase/undo/redo/saveReopen/edit/ground/wall/playSame/backSame/solid + add/group/sprite/newSolid），`--validate` 干净。
- **回归 full：46/46 PASS**（`== summary: PASS=46 FAIL=0 ==`，exit 0；bench-survivor fps=87 ≥65）。首跑 45/46（anim-chain zh 态 `pick/create/reg/zoom` 四注入敏感子断言红）→ 归因 = 环境噪声非本批回归：同跑 en 态同码绿 + 隔离复跑两连绿 + 第二次 full 同树全绿（09 §9 抖动位家族，M7c 批⑩ 先例）。**本批回归步数不变（46 持平），smoke-tile 步扩断言面**。
- 运行环境注：首跑前守卫未拦下交互编辑器（守卫逻辑本身无病——agent 沙箱壳对 `pgrep/ps` 进程视角瞬时受限致静默 continue），用户手动关编辑器后两跑均为干净环境。

## 5. 遗留与移交

- **删除瓦片后续批**：跨场景引用扫描（`*.scene` tilemap 段 + prefab）+ 被引用拒删红字 + 未引用回收（注意 emptyTile/maskToTile 指向该瓦的情形）。
- 真人观感走查（表单/拖放/换贴/组编辑手感）= 用户窗口。
- AGENTS.md 状态段指针随收口更新。
