# B1 调研:Godot 4 内置瓦片地图编辑器的作者交互清单
> **归档注**：调研日期 2026-11-28 · 执行者 = GLM-5.3-Flash 只读调研子智能体 · 性质 = 一次性快照，产出后不再更新；正文逐字保留，file:line 均指调研当日所抓文件快照。
> 原始临时路径：`/tmp/lemon-tilemap-research/B1-godot-builtin-tilemap-editor.md`（同目录 json/html 抓取原始件按归档口径不收）。
> 五路调研总纲与索引：[2026-11-28-tilemap-authoring-research.md](./2026-11-28-tilemap-authoring-research.md)。


调研日期:2026-11-28。方法:按文件抓取 godot-docs master 分支 RST 源码(`tutorials/2d/using_tilemaps.rst`、`tutorials/2d/using_tilesets.rst`、`classes/class_tilemap*.rst`、`classes/class_tileset*.rst`、`classes/class_tiledata.rst`)与 godot 主仓 4.4-stable 编辑器源码单文件(`editor/plugins/tiles/tile_map_layer_editor.cpp`、`tiles_editor_plugin.cpp`、`tile_data_editors.cpp`、`editor/plugins/tiles/tile_map_layer_editor.h`)。行号均指所抓文件。

---

## 1. 工具清单(工具、快捷键、鼠标操作)

### 1.1 工具栏工具与默认快捷键

来源:godot 源码 `editor/plugins/tiles/tiles_editor_plugin.cpp` L305-316(`TilesEditorUtils` 构造函数注册)、`tile_map_layer_editor.cpp` L2214-2320(按钮创建)。

| 工具 | 默认快捷键 | 备注 |
|---|---|---|
| Selection Tool | `S` | 选择已放置瓦片 |
| Paint Tool | `D` | 涂刷 |
| Line Tool | `L` | 直线 |
| Rect Tool | `R` | 矩形 |
| Bucket Tool | `B` | 填充桶 |
| Picker Tool | `P` | 吸管 |
| Eraser Tool | `E` | 擦除开关(tooltip:"Alternatively use RMB to erase tiles.") |
| Place Random Tile(开关)| 无默认键 | 随机瓦片开关 |
| Rotate Tile Left / Right | `Z` / `X` | 作用于待放置 stamp |
| Flip Tile Horizontally / Vertically | `C` / `V` | 同上 |
| Cut / Copy / Paste | `Ctrl+X` / `Ctrl+C` / `Ctrl+V` | 对选区 |
| Cancel | `Esc` | 取消粘贴 |
| Delete | `Del` | 删除选中瓦片 |
| Select Next / Previous Tile Map Layer | `PageDown` / `PageUp` | 层切换(源码 L4423-4424)|

Paint Tool 的 tooltip 原文:"Shift: Draw line." + "Shift: Draw rectangle."(即 Ctrl+Shift,源码 L2224)。

### 1.2 各模式鼠标行为

来源:`tutorials/2d/using_tilemaps.rst` L189-337;修饰键组合另经 `tile_map_layer_editor.cpp` L683-761 交叉验证。

- **Paint**:左键点击或按住拖动放置;**右键=擦除**;按下左键**之前**按住 `Shift` 拖动=画直线;按住 `Ctrl+Shift` 拖动=画矩形;按住 `Ctrl` 点击/拖动=吸管拾取(docs L237-251,与源码 L710-737 一致)。
- **Line**:永远 1 瓦厚;右键=沿直线擦除;多瓦选区沿线重复排列;在 Paint/Eraser 模式中按住 `Shift` 临时切换(docs L253-265)。
- **Rectangle**:轴对齐矩形;右键=矩形擦除;多瓦选区在矩形内重复;`Ctrl+Shift` 临时切换(docs L273-286)。
- **Bucket Fill**:有 **Contiguous** 复选框(默认开)——开启时只替换与落点连通的同 ID 瓦(4 邻接,不含对角);关闭时全图替换同 ID 瓦,若选的是空瓦则替换地图有效包围矩形内全部瓦;右键=把匹配瓦替换为空;多瓦选区在填充区内重复(docs L288-314)。源码还显示按住拖动时沿鼠标轨迹逐点桶填(L743-758)。
- **Picker**:`Ctrl`+点击(或按住拖矩形)拾取,只拾非空瓦;Paint 模式下按住 `Ctrl` 临时拾取(docs L316-326)。
- **Eraser**:与 Paint/Line/Rectangle/Bucket 组合;任何模式右键即临时擦除(docs L328-336)。
- **Selection**:单击或拖矩形框选;**空格不可被选中**;`Shift` 追加、`Ctrl` 从选区去除;`Del` 删除选中瓦;Paint 模式中按 `Ctrl` 临时进入选择(docs L198-214)。源码补充:在已有选区上**无修饰键**左键点击=拖动**移动**整个选区(undo 动作 "Move tiles",源码 L694-703、L1387)。
- **复制/粘贴**:框选→`Ctrl+C`→`Ctrl+V`,粘贴图案**跟随鼠标**,左键落位,再按 `Ctrl+V` 可连续贴;右键或 `Esc` 取消(docs L216-222);粘贴以图案中心对齐鼠标(源码 L872)。
- **TileMap 底部面板内**:中键或右键平移、滚轮缩放(docs L151-155)。
- 绘制视口的平移(空格/中键)属于通用 2D 编辑器行为,瓦片文档未专门记载(见"未取证")。

---

## 2. 笔刷行为

- **多格 stamp**:在 TileMap 面板点击/拖动框选多瓦,`Shift` 追加;选区**允许不连续**,空隙在绘制时保留为空:"The final selection does not have to be contiguous: if there is empty space between selected tiles, it will be left empty in the pattern"(using_tilemaps.rst L157-164)。每次点击/拖动放置整个图案(L233-235)。用 Selection 工具框选已放置图案后可直接用任意绘制模式复涂(L208-209)。
- **图案(pattern)拾取**:Patterns 页签存预制图案:Select 模式框选→`Ctrl+C`→点击 Patterns 页签空白→`Ctrl+V` 存入;使用时点击图案再左键放置;与 Line/Rect/Bucket 组合同样重复排列(docs L373-400)。注意:"patterns are stored in the TileSet resource",可跨 TileMapLayer 复用(L402-406)。
- **随机选择与 probability**:随机开关开启后从当前所选瓦片中随机取一,支持 Paint/Line/Rect/Bucket(docs L341-345);权重来自 `TileData.probability`——"Relative probability of this tile being selected when drawing a pattern of random tiles"(class_tiledata.rst L235,默认 1.0)。alternative tile 各有自己的 TileData,因此**每个 alternative 可单独设权重**;源码 `_pick_random_tile` 按 `sum += tile_data->get_probability()` 加权、以 `empty_probability = sum * scattering` 加入"不放置"概率(源码 L1035-1054)。
- **Scattering**:大于 0 时按概率不放置,用于大面积稀疏点缀(grass/crumbs);Eraser 不受随机/散布影响,选区内必删(docs L347-371)。
- **随机翻转/旋转**:编辑器没有"随机翻转"开关;随机性只来自多选+probability。翻转/旋转是通过工具栏 Z/X/C/V 在**放置时手动变换**当前 stamp——4.2 起无需预建 alternative:"you can rotate any tile while placing it in the TileMap editor by using the rotation/flip buttons"(using_tilesets.rst L587-592)。变换实现会重排多瓦 stamp 的格子布局并对 alternative 的 flip/transpose 位做组合变换(源码 `_apply_transform` + `_get_transformed_alternative`,L1503-1560)。
- **拾取是否含 alternative**:是。拾取/复制以 `TileMapCell(source_id, atlas_coords, alternative_tile)` 三元组经 `get_pattern` 捕获,粘贴时原样写回(源码 L554、L1489-1493)。
- **绘制预览**:拖动/粘贴过程中,预览瓦片以 **50% 透明度**实时绘制在视口(`modulate * Color(1,1,1,0.5)`,源码 forward_canvas_draw_over_viewport);粘贴图案中心跟随鼠标。

---

## 3. 选区操作

- 选择工具语义见 §1.2(不可选空格、Shift 追加、Ctrl 去除、Del 删除、拖动移动)。
- Cut(`Ctrl+X`)= 复制 + 删除;Copy(`Ctrl+C`);Paste(`Ctrl+V`,跟随鼠标可多次落位);Cancel(`Esc`);Delete(`Del`)。undo 动作名:"Delete tiles"、"Move tiles"、"Paste tiles"(源码 L561、L1387、L1488)。
- 高级变换:Rotate Left/Right(Z/X)、Flip H/V(C/V)四个按钮作用于**当前待放置 stamp**(若当前是选区,则先转换为 pattern 再变换;单瓦保持原位,多瓦绕组重排),变换同样编码进 alternative 的 flip/transpose 位(源码 L1503-1560)。
- 工具栏 **Advanced 菜单**(扳手图标)只有两项:"Automatically Replace Tiles with Proxies" 与 "Extract TileMap layers as individual TileMapLayer nodes"(源码 L4514-4519)——后者用于把旧 TileMap 节点迁移为 TileMapLayer(见 §6)。
- 没有发现面向"已放置瓦片"的独立旋转/翻转批量菜单;变换都走 stamp。图层级"清除"用运行时 API `TileMapLayer.clear()`(编辑器内未见专门按钮)。

---

## 4. 地形集(Terrain sets)

### 4.1 匹配模式原文

`class_tileset.rst` L530-546(enum `TerrainMode`):

- `TERRAIN_MODE_MATCH_CORNERS_AND_SIDES = 0`:"Requires both corners and side to match with neighboring tiles' terrains."
- `TERRAIN_MODE_MATCH_CORNERS = 1`:"Requires corners to match with neighboring tiles' terrains."
- `TERRAIN_MODE_MATCH_SIDES = 2`:"Requires sides to match with neighboring tiles' terrains."

using_tilesets.rst L442-450:"Each terrain set is assigned a mode from **Match Corners and Sides**, **Match Corners** and **Match sides**…The above modes correspond to the previous bitmask modes autotiles used in Godot 3.x: 2×2, 3×3 or 3×3 minimal. This is also similar to what the Tiled editor features."

**47/16 瓦片数**:所抓文档中均无此数字(全文 grep 无),记为未取证。

### 4.2 peering bits

- 定义:每瓦 Terrain 数据 = 中心 terrain ID + 最多 8 个方向 bit(`TileData.set_terrain_peering_bit(peering_bit: CellNeighbor, terrain)`);方向枚举 `CellNeighbor` 含 4 边 + 4 角(class_tiledata.rst L518、L736;class_tileset.rst CellNeighbor 枚举)。
- `-1` 是特殊值指空位:"The peering bits determine which tile will be placed depending on neighboring tiles. ``-1`` is a special value which refers to empty space."(using_tilesets.rst L485-488)。示例语义:所有 bit≥0 → 仅当 8 邻全同 terrain 才出现;上方三 bit=-1 → 上方(含对角)为空才出现(L490-494)。
- 作者标注方式(TileSet 编辑器):先在 Inspector 建 terrain set、再在 set 内建 terrain("you **must** create one or more terrains *within* the terrain set",L460);Select 模式点选瓦片,中栏展开 **Terrains** 设 terrain set / terrain ID(L468-472),然后对 **Terrain Peering Bits** 涂刷。实际交互(源码 tile_data_editors.cpp L2264-2284、L2289-2346):瓦片上绘出**中心多边形(=terrain)+ 周围 8 个多边形(=peering bits)**,左键拖动沿轨迹涂当前 terrain,右键涂 -1 清除,`Ctrl+Shift` 拖动矩形批量涂,`Ctrl`/吸管点击拾取现有值;跨瓦拖动连续标注。

### 4.3 地形绘制模式

using_tilemaps.rst L416-428:"There are 3 kinds of painting modes available for terrain connections:**Connect**, where tiles are connected to surrounding tiles on the same TileMapLayer.**Path**, where tiles are connected to tiles painted in the same stroke (until the mouse button is released).Tile-specific overrides to resolve conflicts or handle situations not covered by the terrain system."

"The Connect mode is easier to use, but Path is more flexible…Path can allow roads to be directly adjacent to each other without being connected to each other, while Connect will force both roads to be connected."(L425-428)

源码 tooltip 逐字:`"Connect mode: paints a terrain, then connects it with the surrounding tiles with the same terrain."`、`"Path mode: paints a terrain, then connects it to the previous tile painted within the same stroke."`(tile_map_layer_editor.cpp L3416、L3422)。第三项不是按钮而是从瓦片列表选具体瓦片 override(类型枚举仅 `SELECTED_TYPE_CONNECT/PATH/PATTERN`,tile_map_layer_editor.h L299-303)。**任务里写的 "Paint Terrain Fill" 在 4.4 源码与文档中均不存在**(见"未取证")。

### 4.4 成本与文档承认的痛点

- 动机:"While these can be placed manually, this quickly becomes tedious."(using_tilesets.rst L434-437)。
- 配置成本:per-tile 指定 terrain set/terrain ID + 逐 bit 涂刷(见 4.2);terrain set ID 与 terrain ID 均从 0 起且相互独立(L474-477)。
- 运行时风险:"To work correctly, this method requires the TileMapLayer's TileSet to have terrains set up with all required terrain combinations. Otherwise, it may produce unexpected results."(class_tilemaplayer.rst L861)

### 4.5 运行时 API

`TileMapLayer.set_cells_terrain_connect(cells, terrain_set, terrain, ignore_empty_terrains=true)`:更新 cells 使其使用给定 terrain,与邻接同 terrain 瓦连接,"might update neighboring tiles if needed to create correct terrain transitions";`set_cells_terrain_path(path, …)` 连接 path 中相邻瓦;`ignore_empty_terrains=true` 时匹配忽略空 terrain(class_tilemaplayer.rst L851-877)。旧 TileMap 节点有同名方法。

---

## 5. TileSet 资产结构

来源:class_tileset.rst L22-32、class_tilesetatlassource.rst L18-30、class_tiledata.rst、using_tilesets.rst。

- **结构**:"A TileSet is a library of tiles for a TileMapLayer. A TileSet handles a list of TileSetSource"——source 分两类:`TileSetAtlasSource`(图集,"An atlas is a grid of tiles laid out on a texture",每格需 `create_tile` 显式暴露,可多格尺寸)与 `TileSetScenesCollectionSource`(场景瓦,每实例化一份,性能开销大)。瓦片三元组定位:`source_id + atlas_coords + alternative_id`。
- **属性层系统**:TileSet 用"property layers"控制瓦片暴露哪些属性:physics layer(collision layer/mask/priority/physics material)、navigation layer、occlusion layer(light mask/sdf collision)、custom data layer(名字+Variant 类型)——各层可增删/排序/移动。
- **每瓦属性(TileData)**:`flip_h/flip_v/transpose`、`texture_origin`、`modulate`、`material`、`probability`、`terrain_set/terrain` + peering bits、`y_sort_origin`("Vertical point of the tile used for determining y-sorted order")、`z_index`、`constant_linear/angular_velocity`、每 physics layer 多个碰撞多边形(one-way、one-way margin)、每 occlusion layer 遮挡多边形、navigation polygon、custom data 键值。
- **alternative tiles**:`create_alternative_tile`;主瓦 = alternative 0;alternative 显示在基瓦右侧;可配 flip/transpose/texture_origin/modulate/material/z_index/y_sort_origin 等;**不继承基瓦属性**("none of the properties from the base tile are inherited",using_tilesets.rst L650-654);改 Alternative ID 会破坏已有地图(L622-624)。
- **动画**(per-tile,atlas source 上):`set_tile_animation_columns`(0=帧横排单行)、`separation`(帧在图集中的排布间隔)、`frames_count`、`frame_duration`(逐帧时长)、`speed`(倍速)、`total_duration`;播放模式 `TILE_ANIMATION_MODE_DEFAULT`(同步)与 `TILE_ANIMATION_MODE_RANDOM_START_TIMES`(随机相位)。
- **图集参数**:margins(边缘留白)、separation(格间距)、texture region size、Use Texture Padding(1px 透明边防渗色,"It's recommended to leave this enabled")、UV clipping。
- **其他**:patterns 存在 TileSet;tile proxies(按 source/coords/alternative 三级映射)在改 ID/合并图集时保持旧引用可解析,atlas merging 工具自动建立。

---

## 6. TileMapLayer 节点特性

来源:class_tilemaplayer.rst;class_tilemap.rst L10-12。

- **与旧 TileMap 的关系**:TileMap 已弃用:"**Deprecated:** Use multiple TileMapLayer nodes instead."迁移入口为 TileMap 底面板工具菜单 "Extract TileMap layers as individual TileMapLayer nodes"。TileMapLayer 单层单节点,多层用多个节点组合。
- **数据**:全部更新在帧末批处理,`update_internals()` 可强制提前;序列化坐标限 16 位有符号(-32768..32767,越界 wrap);原始数据为 `tile_map_data: PackedByteArray`。
- **属性**:`enabled`、`tile_set`;渲染:`y_sort_origin`(层级偏移,叠加到每瓦的 y_sort_origin,"fake a different height level")、`x_draw_order_reversed`(需 Y-sort)、`rendering_quadrant_size = 16`(一个 quadrant 合成一个 canvas item,16×16=256 瓦;**Y-sort 时不适用**,改按 Y 分组);物理:`collision_enabled`、`physics_quadrant_size = 16`(象限内相似物理属性碰撞形合并;设 1 禁用分块)、`use_kinematic_bodies`(移动平台需要)、`collision_visibility_mode`;遮挡/导航:`occlusion_enabled`、`navigation_enabled` 及各自 visibility mode。
- **物理体生成时机**:文档层面只给出机制(碰撞形按物理象限分块合并、可选 kinematic 体、`get_coords_for_body_rid`/`has_body_rid` 以象限为单位查体),未明写"进入树何时创建"(见"未取证")。
- **运行时读写 API**:`set_cell(coords, source_id, atlas_coords, alternative_tile)`、`erase_cell`、`get_cell_source_id/atlas_coords/alternative_tile/tile_data`、`get_used_cells`/`get_used_cells_by_id`/`get_used_rect`、`get_pattern`/`set_pattern`/`map_pattern`、`local_to_map`/`map_to_local`、`get_neighbor_cell`/`get_surrounding_cells`、`fix_invalid_tiles`、`notify_runtime_tile_data_update`、`update_internals`、`clear`。
- **缺失瓦片处理**:TileSet 删掉被引用瓦后地图显示占位符,"placeholders are **not** visible in the running project, but the tile data is still persisted…Once you re-add a tile with the matching ID, the tiles will appear"(using_tilemaps.rst L454-474)。

---

## 7. 作者工作流成本

从"导入一张图集"到"画地图"(using_tilesets.rst L46-149 + using_tilemaps.rst L32-34,共约 6 步):

1. 建 TileMapLayer 节点 → Inspector 新建 TileSet 资源;
2. 设 tile size(**必须先于建 atlas**,"If relying on automatic tiles creation…you must set the tile size before creating the atlas",L71-74);
3. 底部 TileSet 面板拖入图集图片,选 Yes 自动生成瓦片(全透明格不生成,L76-92);
4. (可选)Eraser 工具/右键 Delete 删除多余瓦(L94-105);
5. 调 atlas 属性(margins/separation/region size/padding,L118-149);
6. TileSet 另存为外部资源供多关卡复用(using_tilemaps.rst L32-34);
7. TileMap 面板选瓦片(单/多/alternative/场景瓦)即可画。

要画地形再追加 3 步:Inspector 建 terrain set(选模式)→ set 内建 terrain → Select 模式逐瓦指定 ID 并涂 peering bits(见 §4.2);然后才能在 Terrains 页签选 terrain + Connect/Path 绘制。

文档承认的最繁琐点:
- 碰撞逐瓦配置:"If you have a large tileset, specifying the collision for each tile individually could take a lot of time."(using_tilesets.rst L359-366)→ 官方缓解:多瓦批量赋属性(L518-539)+ **tile property painting**(配置好属性后左键/拖动"刷"到瓦片上,"especially useful with…collision shapes",L550-575)+ `F` 键套默认矩形碰撞(L321-329)。
- 地形逐瓦标注:上文 "quickly becomes tedious" 的动机(L434-437)+ per-tile 的 set/terrain ID + peering bits 三段式配置。
- alternative 不继承属性,变体多时重复劳动(L650-654)。
- 官方还提供:图集自动生成、Atlas Merging 工具 + tile proxies 修补引用(L209-236)。

---

## 8. 给 Lemon 的启示(成熟编辑器值得对齐的交互点,≤12 条)

1. **Paint 工具上叠加修饰键**:Shift=直线、Ctrl+Shift=矩形、Ctrl=吸管、右键=擦除,单工具覆盖五种操作,减少模式切换(using_tilemaps.rst L237-251)。
2. **多瓦 stamp 选区允许不连续**,空隙保留为空,可画"大树/平台"结构(using_tilemaps.rst L157-164)。
3. **直线/矩形/桶填对多瓦图案做重复排列**,图案沿形状自动平铺(using_tilemaps.rst L261-308)。
4. **加权随机瓦片 + Scattering 空置率**,probability 挂在每瓦(含 alternative)数据上(using_tilemaps.rst L338-371;class_tiledata.rst L235)。
5. **选区拖动即移动已放置瓦片**,配合 Cut/Copy/Paste(粘贴跟随鼠标、可连贴、Esc 取消)(源码 L694-703、L575-588;docs L216-222)。
6. **放置时变换 stamp**(Z/X/C/V 旋转/翻转),4.2 起免建 alternative(using_tilesets.rst L587-592)。
7. **Pattern 库持久化在 TileSet 资源**,跨地图/跨层复用(using_tilemaps.rst L373-406)。
8. **地形三匹配模式 + Connect/Path 两档绘制语义** + 手选具体瓦片 override 处理冲突(using_tilemaps.rst L416-428)。
9. **peering bits 可视化涂刷**:瓦片上画中心+8 向多边形,拖刷/右键清/Ctrl+Shift 批量/Ctrl 拾取——比逐 bit 勾选快得多(源码 tile_data_editors.cpp L2264-2346)。
10. **属性层架构**(physics/occlusion/navigation/custom data 层)+ 多瓦批量赋值 + 属性刷 + `F` 默认矩形碰撞,正面回应"逐瓦配置费时"(using_tilesets.rst L209-407、L518-575)。
11. **缺失瓦片占位显示且数据保留**,重加同 ID 即恢复,另有 `fix_invalid_tiles` 兜底(using_tilemaps.rst L454-474;class_tilemaplayer.rst)。
12. **图集自动切瓦(非透明检测)+ tile proxies** 在改 ID/合并图集时自动修补旧引用,地图数据不碎(using_tilesets.rst L76-92、L209-236)。

---

## 未取证 / 存疑

1. **47/16 最小瓦片数**:任务提到的 "3×3 minimal=47、2×2 minimal=16" 在所抓全部 RST 中无此数字;文档只说模式对应 Godot 3 的 "2×2, 3×3 or 3×3 minimal" bitmask(using_tilesets.rst L446-450)。未取证。
2. **地形绘制 "Fill" 模式**:4.4-stable 源码的 terrain 选择类型枚举只有 CONNECT/PATH/PATTERN(tile_map_layer_editor.h L299-303),文档也只列 Connect/Path/具体瓦片三项;"Paint Terrain Fill" 未取证(疑为对 Tiled 或旧版记忆的混入)。
3. **绘制视口中的平移**(空格拖动/中键):属于通用 2D 编辑器行为,瓦片文档未记载;文档只写了底部面板的中/右键平移。
4. **物理体创建的确切时机**(进树时/首次修改时):文档只描述象限分块合并与 kinematic 选项,未写明创建时机。
5. **版本口径**:类文档取 godot-docs master,编辑器源码取 4.4-stable(master 已把 tiles 插件目录迁走、原路径 404);两者存在小版本错位,个别 UI 细节在更新版本可能不同。
6. **`class_terrainset.rst` 不存在**:Godot 4 无独立 TerrainSet 类,地形集 API 全部在 TileSet 类上(经 classes 目录列表 grep terrain 确认为空)。
7. 编辑器内是否有"清除整层"按钮、图层右键菜单具体项:未逐项取证。
