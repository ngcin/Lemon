# TileMapDual（dual-grid 16 瓦）技术简报

> **归档注**：调研日期 2026-11-28 · 执行者 = GLM-5.3-Flash 只读调研子智能体 · 性质 = 一次性快照，产出后不再更新；正文逐字保留，file:line 均指调研当日 TileMapDual 快照（`main` @ `b4dc775`，v5.0.3）。
> 原始临时路径：`/tmp/lemon-tilemap-research/A-tilemapdual-dual-grid.md`。原文超 ~30KB，按 `docs/README.md` 拆分口径分两档：**本档 = 之一「算法与实现」（§1–§6、§9–§10）**；之二 = §5b、§7、§8、未取证（[作者体验、边界与未取证](./2026-11-28-tilemap-research-a2-dual-grid-authoring.md)）。
> 章节号沿用原文编号，文内「§N」互引以两分合读为准。五路调研总纲与索引：[2026-11-28-tilemap-authoring-research.md](./2026-11-28-tilemap-authoring-research.md)。

- **快照**：`git clone --depth 1`，分支 `main`，commit **`b4dc775`**，tag `v5.0.3`（2026-11-28 拉取）。下文所有 `file:line` 均以该快照为准，路径省略前缀 `addons/TileMapDual/`。
- **只读声明**：本调研零代码改动、未构建、未跑测试、无 git 写操作；仓库仅浅克隆到 `/tmp/lemon-research-dual-ASilEa/`。
- **补充指令已覆盖**：第 5b 节「绘制体验（作者视角）」为追加章节。

---

## 1. 仓库概览

**许可证**：MIT（`LICENSE:1-3`，Copyright (c) 2024 Pablo Gila-Herranz (@GilaPixel)）。

**Godot 版本**：`project.godot:15` `config/features=PackedStringArray("4.5", "Forward Plus")`；代码同时兼容 4.3（`godot_4_3_compatibility` 分支，`tile_map_dual.gd:15`、`_godot_is_below_4_4()` `tile_map_dual.gd:152-154`）。v5 重写后附带 v4.0.3 遗留节点 `TileMapDualLegacy`（仅支持 square/isometric，README「TileMapDualLegacy stable version」节）。

**目录结构**：
```
addons/TileMapDual/   插件全部脚本（14 个 .gd + 2 个 svg 图标 + ghost shader/material）
assets/               素材：各网格形状的 16 瓦模板图 + assets/tileset/*.tres 预配好的 TileSet 资源
docs/                 教学视频/动图（setup.mp4、demo_iso.mp4、multiple_layers.mp4 等）+ 参考模板图
examples/             9 个示例场景 .tscn
project.godot         Godot 4.5 工程（含输入映射与插件启用）
```

**核心脚本清单**（每个一句话职责）：

| 脚本 | 行数 | 职责 |
|---|---|---|
| `tile_map_dual.gd` | 176 | 主节点 `TileMapDual extends TileMapLayer`（= 世界格），隐身自身、把引擎 `_update_cells` 回调转给 Display、暴露 `draw_cell/get_cell` API |
| `display.gd` | 164 | `Display extends Node2D` 容器：按 GridShape 创建/销毁 1–2 个显示层，持有 TileCache 与 TerrainDual |
| `display_layer.gd` | 104 | 显示层 `extends TileMapLayer`：半格偏移定位、按世界格变更重算显示瓦 |
| `terrain_dual.gd` | 196 | 读 TileSet → 确定 Neighborhood（方形/等距/三角），建 `terrains` 字典与每层规则 |
| `terrain_layer.gd` | 126 | 单显示层的规则 trie：注册瓦片 peering bits、查找映射、加权随机变体 |
| `terrain_preset.gd` | 375 | 16 瓦（方形）与 8+8 瓦（三角）模板预设，编辑器内自动写 terrain/peering bits |
| `tile_set_watcher.gd` | 175 | 轮询 TileSet 的增删/尺寸/形状/atlas 变化并转发信号 |
| `atlas_watcher.gd` | 74 | 监视单个 atlas：检测 Godot「自动建瓦」完成、上抛 `atlas_autotiled` |
| `tile_cache.gd` | 76 | 世界格缓存（cell → {sid,tile,terrain}），支持 xor 增量对比 |
| `cursor_dual.gd` | 41 | 运行时演示用鼠标笔刷（Sprite2D），左/右键画/擦，数字键换地形 |
| `plugin.gd` | 78 | EditorPlugin 入口：注册 3 个自定义类型、注入编辑器专属 `autotile/popup` 函数 |
| `tile_map_dual_legacy.gd` | 408 | v4.0.3 稳定版遗留实现（硬编码 16 表位运算，square/iso only） |
| `util.gd` / `set.gd` | 61/78 | 邻居方向反转等工具 / GDScript 缺失的 Set 数据结构 |
| `ghost.gdshader` | 4 | 世界格隐身 shader（所有像素 alpha=0） |

**示例工程**：`examples/` 共 9 个：AllShapes（6 种网格形状 + legacy）、CustomDrawingSprites、Hexagonal、Isometric、Jess（jess::codes 素材）、MultipleAtlases、MultipleLayers（草/滩双层多地形）、Random（probability 变体）、Shaders。每个场景挂一个 `CursorDual` 供运行时鼠标绘制。

**示例素材（16 瓦模板图）**：方形标准模板 = `assets/tileset_standard.png`（4×4、每瓦 64×64，见 `assets/tileset/square.tres` 的 `texture_region_size = Vector2i(64, 64)`），固定布局：**空瓦在左下角 (0,3)、满瓦在 (2,1)**（`terrain_preset.gd:22-23` `'bg': Vector2i(0,3), 'fg': Vector2i(2,1)`，README「Basic usage」节同述）。同族还有 `tileset_jess.png`、`tileset_grass.png`、`tileset_sand.png`、`tileset_grass_random.png`、`tileset_iso.png`（64×32）、brick/hex 系列（文件名即规格，如 `Hex Dual Hori Flat - 64x48tri 64x64hex.png`）。

---

## 2. 数据模型

**世界格与显示格都是 TileMapLayer**：
- 世界格 = `TileMapDual` 节点本身（`tile_map_dual.gd:3-4`），**用户画地形的地方**，运行时被 `ghost_material` 隐身（`tile_map_dual.gd:27`、`108-125`；`ghost.gdshader` 全像素置 0 alpha）。
- 显示格 = 世界格子节点 `Display`（Node2D）下的 1–2 个 `DisplayLayer`（`display.gd:144-152`），**只负责渲染**，由规则自动计算，玩家/作者从不直接编辑。
- 另有 `TileCache`（`tile_cache.gd:16` `Dictionary[Vector2i, Dictionary]`，值含 `sid/tile/terrain`）作为世界格的权威镜像缓存，供查邻域地形与增量对比。

**尺寸关系**：显示层与世界层共用同一坐标系与同一 tile_set（`display_layer.gd:28`），**不是 (W+1)×(H+1) 的独立数组**；但显示瓦的有效活跃范围比世界范围**各方向多 1 格**：世界格 (x,y) 影响 4 个显示格 (x,y)、(x+1,y)、(x,y+1)、(x+1,y+1)（由 `display_layer.gd:76-84` 的路径反转传播推出），反之显示格 (cx,cy) 探测世界格 (cx-1,cy-1)、(cx,cy-1)、(cx-1,cy)、(cx,cy) 四角。即 W×H 世界格最多产生 (W+1)×(H+1) 个显示瓦，纯空区域自动被擦除（见第 5 节边界处理）。

**坐标换算**：同一整数坐标系，无换算函数；换算只体现在**节点像素偏移**上。

**像素偏移**（`display.gd:21-74` GRIDS 常量，单位=瓦；`display_layer.gd:34-35` `position = offset * Vector2(tile_size)`）：

| GridShape | 层数 | offset（瓦单位） |
|---|---|---|
| SQUARE | 1 | (-0.5, -0.5) |
| ISO | 1 | (0, -0.5) |
| HALF_OFF_HORI | 2 | (0,-0.5) 与 (-0.5,-0.5) |
| HALF_OFF_VERT | 2 | (-0.5,0) 与 (-0.5,-0.5) |
| HEX_HORI | 2 | (0,-3/8) 与 (-0.5,-3/8) |
| HEX_VERT | 2 | (-3/8,0) 与 (-3/8,-0.5) |

即方形网格显示层整体偏移**半格**（节点 position，非 tile_set 内偏移）。

**地形标识**：Godot 原生 **int 型 terrain id**，固定在 terrain set 0、`TERRAIN_MODE_MATCH_CORNERS` 模式（`terrain_preset.gd:200-205`：terrain 0 名为 `"<any>"` 即背景；`terrain_dual.gd:121` `terrains: Dictionary[int, Dictionary]` 把每个 terrain id 映到其代表瓦 {sid,tile}）。世界格某格是什么地形 = 该格 TileData 的 `terrain` 字段（`tile_cache.gd:56`；`get_cell()` 直接返回它，`tile_map_dual.gd:96-97`）。

---

## 3. 选瓦算法（核心）

### 3.1 四角编码

方形网格下，一个显示瓦的四个象限分别对应它覆盖到的 4 个世界格的地形。**bit 编码（LSB=bit0）**，由 `terrain_preset.gd:286-291` 的写法直接定义：

```
bit0 = 显示瓦左上象限 = 世界格 (cx-1, cy-1)（左上世界格）的地形
bit1 = 显示瓦右上象限 = 世界格 (cx,   cy-1)（正上世界格）的地形
bit2 = 显示瓦左下象限 = 世界格 (cx-1, cy  )（左方世界格）的地形
bit3 = 显示瓦右下象限 = 世界格 (cx,   cy  )（自身位置世界格）的地形
code = b0 | b1<<1 | b2<<2 | b3<<3   （二值地形时取 0..15）
```

这个顺序来自 SQUARE 邻域表（`terrain_dual.gd:25-40`）：`terrain_neighborhood = [TOP_LEFT_CORNER, TOP_RIGHT_CORNER, BOTTOM_LEFT_CORNER, BOTTOM_RIGHT_CORNER]`（读显示瓦自身的 4 个角 peering bit），`display_to_world_neighborhood = [[TOP_LEFT_CORNER], [TOP_SIDE], [LEFT_SIDE], []]`（运行时从显示格走到 4 个世界格的路径）。

### 3.2 核心查找函数摘录

规则注册（编辑器一次性写入，索引 i 的二进制位直接生成 peering bits——**这是整个插件最妙的一行代码**）：

```gdscript
// terrain_preset.gd:275-294（节选核心循环）
var layers: Array = TerrainDual.NEIGHBORHOOD_LAYERS[neighborhood]
var sequences: Array = preset.layers
for j in layers.size():
    var terrain_neighborhood = layers[j].terrain_neighborhood
    var sequence: Array = sequences[j]
    for i in sequence.size():
        var tile: Vector2i = sequence[i]
        atlas.create_tile(tile)
        var data: TileData = atlas.get_tile_data(tile, 0)
        data.terrain_set = 0
        for neighbor in terrain_neighborhood:
            data.set_terrain_peering_bit(
                neighbor,
                [terrain_background, terrain_foreground][i & 1],
            )
            i >>= 1
atlas.get_tile_data(preset.bg, 0).terrain = terrain_background
atlas.get_tile_data(preset.fg, 0).terrain = terrain_foreground
```

运行时查表（trie + 回退 + 加权随机）：

```gdscript
// terrain_layer.gd:66-89（apply_rule 全文）
func apply_rule(terrain_neighbors: Array, cell: Vector2i) -> Dictionary:
	var is_empty: bool = terrain_neighbors.all(func(terrain): return terrain == -1)
	if is_empty:
		return TILE_EMPTY
	var normalized_neighbors = terrain_neighbors.map(normalize_terrain)

	var node := _rules
	for terrain in normalized_neighbors:
		if terrain not in node:
			terrain = 0            # 未注册的地形当作背景 0 处理
		if terrain not in node:
			return TILE_EMPTY      # 完全无规则 → 擦除
		node = node[terrain]
	if 'mappings' not in node:
		return TILE_EMPTY

	#random tile selection
	var weights: Array = []
	var index: int = 0
	for mapping in node.mappings:
		weights.append(mapping.prob)
	rand.seed = hash(str(cell) + str(global_seed))   # 按格子确定性随机
	index = rand.rand_weighted(weights)
	return node.mappings[index]
```

显示瓦更新（把世界格变更换算成显示格、再查规则）：

```gdscript
// display_layer.gd:76-104（节选）
func update_tiles(cache: TileCache, updated_world_cells: Array) -> void:
	var already_updated := Set.new()
	for path: Array in _terrain.display_to_world_neighborhood:
		path = path.map(Util.reverse_neighbor)      # 路径反转：世界格 → 受影响显示格
		for world_cell: Vector2i in updated_world_cells:
			var display_cell: Vector2i = follow_path(world_cell, path)
			if already_updated.insert(display_cell):
				update_tile(cache, display_cell)

func update_tile(cache: TileCache, cell: Vector2i) -> void:
	var get_cell_at_path: Callable = func(path):
		return cache.get_terrain_at(follow_path(cell, path))
	var terrain_neighbors: Array = _terrain.display_to_world_neighborhood.map(get_cell_at_path)
	var mapping: Dictionary = _terrain.apply_rule(terrain_neighbors, cell)
	var sid: int = mapping.sid
	var tile: Vector2i = mapping.tile
	set_cell(cell, sid, tile)

func follow_path(cell: Vector2i, path: Array) -> Vector2i:
	for neighbor: TileSet.CellNeighbor in path:
		cell = get_neighbor_cell(cell, neighbor)
	return cell
```

v4 遗留版的等价位求和写法（更直白，可作 C++ 参照）：

```gdscript
// tile_map_dual_legacy.gd:385-397（节选）
# We perform a bitwise summation over the sketched neighbours
var _tile_key: int = 0
if _is_world_tile_sketched(_top_left) == 1:
    _tile_key += Location.TOP_LEFT      # = 1
if _is_world_tile_sketched(_low_left) == 1:
    _tile_key += Location.LOW_LEFT      # = 2
if _is_world_tile_sketched(_top_right) == 1:
    _tile_key += Location.TOP_RIGHT     # = 4
if _is_world_tile_sketched(_low_right) == 1:
    _tile_key += Location.LOW_RIGHT     # = 8
var _coords_atlas: Vector2i = _NEIGHBORS_TO_ATLAS[_tile_key]
display_tilemap.set_cell(_display_cell, _atlas_id, _coords_atlas)
```

（legacy 位序与 v5 不同：`Location` 枚举 TL=1/LL=2/TR=4/LR=8，`tile_map_dual_legacy.gd:11-16`，所以两者查表数组顺序不同但 16 瓦素材布局一致。）

### 3.3 16 例对照表

素材位置 = 方形 'Standard' 预设序列 `terrain_preset.gd:27-43`，并经 `assets/tileset/square.tres` 的 peering bits 逐瓦核对一致（如 `square.tres:45-50` (2,3) 为 BL+TR；`:63-68` (0,1) 为 TL+BR；`:99-105` (2,1) 全 1 且 terrain=1）：

| code | b3 b2 b1 b0（BR BL TR TL） | 显示瓦形态 | 4×4 图集坐标 |
|---|---|---|---|
| 0  | 0000 | 全空（底色瓦，terrain=0） | (0,3) |
| 1  | 0001 | 左上 1/4 象限（外角） | (3,3) |
| 2  | 0010 | 右上 1/4 象限（外角） | (0,2) |
| 3  | 0011 | 上半块（边） | (1,2) |
| 4  | 0100 | 左下 1/4 象限（外角） | (0,0) |
| 5  | 0101 | 左半块（边） | (3,2) |
| 6  | 0110 | **对角棋盘 \**（TR+BL，副对角线） | (2,3) |
| 7  | 0111 | 内角（缺口在右下 BR） | (3,1) |
| 8  | 1000 | 右下 1/4 象限（外角） | (1,3) |
| 9  | 1001 | **对角棋盘 /**（TL+BR，主对角线） | (0,1) |
| 10 | 1010 | 右半块（边） | (1,0) |
| 11 | 1011 | 内角（缺口在左下 BL） | (2,2) |
| 12 | 1100 | 下半块（边） | (3,0) |
| 13 | 1101 | 内角（缺口在右上 TR） | (2,0) |
| 14 | 1110 | 内角（缺口在左上 TL） | (1,1) |
| 15 | 1111 | 全满（前景瓦，terrain=1） | (2,1) |

合计 = 1 满块 + 2 横半块 + 2 竖半块 + 4 外角象限 + 4 内角 + 2 对角棋盘 + 1 空 = **16**（README 说的 "15 tiles" 指除去空瓦）。等距网格同表（拓扑同为 SQUARE，4 个「角」换成 top/right/left/bottom corner，`terrain_preset.gd:11-16`、`terrain_dual.gd:42-57`）；三角/六角拓扑每层 3 角 → 2³=8 瓦 × 2 层 = 16（`terrain_dual.gd:59-116`）。

### 3.4 对角棋盘歧义

**不存在歧义，也无需特判代码**：dual-grid 的四角元组唯一确定瓦片，code 6（TR+BL）与 code 9（TL+BR）是素材里两张不同的瓦（见上表），查找时按四角地形精确命中；`grep -rn "diagonal|ambiguous|checker"` 在 addons/ 下零命中（仅 SVG 元数据误中）。真正的「对角歧义」是经典 blob 47 瓦在同一格上取样时的问题——dual-grid 把取样点挪到格角后问题在结构上消失了。`apply_rule` 里唯一的「歧义处理」是多地形混合时的 trie 回退（见第 4 节）。

---

## 4. 多地形

**机制 = 每种地形一套 16 瓦 + 多个 TileMapDual 节点堆叠**，不是「地形配对」也不是「每对地形一套瓦」：
- README「Multiple terrains」节原文："To use more than two terrain types, it is highly encouraged to use multiple TileMapDual layers"。
- 示例 `examples/MultipleLayers.tscn:232-260`：`Beach` 与 `Grass` 两个 TileMapDual 兄弟节点（各挂独立 TileSet 与 tile_map_dual.gd 脚本），两个 CursorDual 分别绑一层，靠 CanvasItem 绘制顺序叠加（`Display` 初始化 `y_sort_enabled = true`，`display.gd:116`）。
- 单个 atlas 的自动预设只写「背景 0 vs 自己的前景 N」一对过渡：`terrain_preset.gd:216-225` `new_terrain()` 给每张新图集分配递增的 terrain id，`write_preset()` 只用 `[terrain_background, terrain_foreground]` 两个值写 peering bits（`terrain_preset.gd:288-290`）。

**同一显示瓦四角出现 ≥3 种地形的裁决**（单层内代码事实）：`TileMapDual` 单层理论支持任意 terrain id（trie 键为任意 int），但标准预设只为 {0,1} 注册分支。查表时（`terrain_layer.gd:72-78`）：

```gdscript
for terrain in normalized_neighbors:
    if terrain not in node:
        terrain = 0        # 没有该地形的分支 → 冒充背景 0
    if terrain not in node:
        return TILE_EMPTY
    node = node[terrain]
```

即混合角落（如 [1,2,0,0]）会沿 trie 把「没注册的地形」**降级为背景 0**，解析成先注册那一方的边界瓦——裁决顺序由 trie 结构决定，不是按地形 id 优先级；完全无分支则擦除。跨层（多 TileMapDual 堆叠）时根本不进同一套规则，视觉冲突由层叠绘制顺序决定（上层遮下层），issue #54 正是抱怨这种透明叠层的局限（"sand doesn't connect diagonally"）。

**套数计算**（按本插件模型）：
- N 种地形按「层级堆叠」做：底层 1 套 + 上层 N−1 套（每套 16 瓦，过渡画在透明底上）= **N 套**；
- 若要求**每一对地形**都有专属过渡美术（如水岸线专画在沙上）：两两组合 **C(N,2) = N(N−1)/2 套**（有序方向再翻倍为 N(N−1) 套）；
- 理论上限：若塞进单层让 trie 全覆盖 N 种地形四角组合，规则数 ~N⁴，美术成本爆炸，插件明确不推荐（issue #32 「Automatically composite tiles」19 条讨论即用户请求解决此问题）。

---

## 5. 编辑流

**设置一个世界格后更新哪些显示格**：`(x,y)` → **`(x,y)、(x+1,y)、(x,y+1)、(x+1,y+1)`** 共 4 格。推导：`display_to_world_neighborhood` 的 4 条路径经 `Util.reverse_neighbor`（`(neighbor+8)%16`，`util.gd:20-21`；与官方枚举 RIGHT_SIDE=0…TOP_RIGHT_CORNER=15 相差 8 互为反向，已对照 docs.godotengine.org TileSet 页核实）反转后即为上列偏移（`display_layer.gd:79-84`）。反向地，显示格 (cx,cy) 依赖世界格 (cx-1,cy-1)、(cx,cy-1)、(cx-1,cy)、(cx,cy)。

**批量填充/画线/画矩形**：
- Godot 编辑器内：TileMapDual 就是 TileMapLayer，**内建瓦片编辑器的铅笔/画线/矩形/油漆桶/橡皮全部可用**（插件未自写任何批量工具；plugin.gd 只注册节点类型）。
- 运行时 API：只有单格 `draw_cell(cell, terrain)`（`tile_map_dual.gd:82-92`，terrain 不在册则擦除）。`set_cells_terrain_connect` 等 Godot 地形批量 API **不可用**（issue #55 明确报告，作者只保证 `set_cell`/`draw_cell` 路径）。

**撤销**：
- 编辑器内画格子 → Godot TileMapLayer 内建 undo/redo（`tile_map_dual.gd:173` 注释 "Called when the user draws on the map or presses undo/redo"，引擎经虚方法 `_update_cells(coords, forced_cleanup)` 回调精确坐标——该虚方法为 Godot 4.4+ 官方 API，docs.godotengine.org class_tilemaplayer "Private Methods" 节）。
- 自动预设写入也走 `EditorUndoRedoManager`（`plugin.gd:67-78`、`terrain_preset.gd:196-236` 全部 add_do/undo_method）。
- 运行时（CursorDual demo）**无撤销**。

**地图边界**：显示格多出的一圈不是预分配的——显示瓦四角全为空（terrain=-1，`tile_cache.gd:73-76`）时 `apply_rule` 返回 `TILE_EMPTY {sid:-1}`，`set_cell(cell,-1,…)` 即擦除（`terrain_layer.gd:5,67-69`）；地图外沿探测值 -1 被 `normalize_terrain(-1→0)` 当背景处理（`terrain_layer.gd:54-56`），于是世界地图边缘自动呈现与背景的过渡。

**鼠标拾取落点**：**世界格**。运行时 `CursorDual._process`：`cell = tilemap_dual.local_to_map(tilemap_dual.get_local_mouse_position())`（`cursor_dual.gd:26`），对世界节点做 map 换算，光标吸附在世界格中心（视觉上落在显示瓦的角点上）。编辑器内则是 Godot 对 TileMapDual（世界层）的拾取。

---

## 6. 渲染与碰撞

**显示层偏移方式**：**节点 `position`**（`display_layer.gd:33-35` `position = offset * Vector2(tile_size)`），并在 tile_size 变化时经 `tileset_resized` 信号重定位（`display_layer.gd:29`）。不使用 TileSet 的 offset 属性，显示瓦与世界瓦共用同一 cell 索引系。

**碰撞**：两者皆可、由作者选择。显示层复制父节点的全部物理属性（`collision_enabled/use_kinematic_bodies/collision_visibility_mode`，`display_layer.gd:47-50`）。物理多边形数据定义在 **TileSet 的瓦片上**——README「Collisions」节建议用两张图集：显示图集（把 hitbox 画在显示瓦上，形状贴合视觉）+ 逻辑图集（world tiles 放寻路等纯逻辑数据）。注意碰撞若放显示层，体感上会随半格偏移错位（issue #68：显示层碰撞在缝隙处产生多余碰撞边界）。世界格本身不渲染但数据可查（`get_cell` 返回地形 id，可直接拿来做寻路/逻辑）。

**chunk/性能**：
- 渲染象限沿用 TileMapLayer 内建 chunk（`rendering_quadrant_size` 复制到显示层，`display_layer.gd:46`）。
- 更新策略：编辑器 = `refresh_time` 0.02s 轮询 TileSet 变化 + 引擎 `_update_cells` 精确坐标回调；游戏内 = `changed` 信号（`tile_map_dual.gd:49-54`）。Godot ≤4.3 无精确回调，走 `godot_4_3_compatibility`：每次变更全量快照 + `TileCache.xor` 差分（`tile_map_dual.gd:162-167`、`tile_cache.gd:60-68`）。
- 单格画除只触发 4 显示格重算并用 Set 去重（`display_layer.gd:78-84`）；v4 时代已有「Single cell updates」优化（issue #27）。

**是否用 Godot 原生 terrain set**：**用了数据格式，没用其绘制逻辑**。terrain set 0 + `TERRAIN_MODE_MATCH_CORNERS`（`terrain_preset.gd:202`），peering bits 只写 4 个角（方形），由设置脚本自动写（第 3 节摘录）。运行时选瓦完全不调 Godot 的 terrain 连接 API（issue #55），而是自己的 trie——原生 terrain 只充当「数据的存放容器 + 手工编辑 UI」。

---

## 9. 理论对照：dual-grid 16 瓦 vs blob 47 瓦 vs Godot 地形集

| 维度 | dual-grid 16 瓦（本插件） | 经典 blob 47 瓦（8 邻域） | Godot MATCH_CORNERS | Godot MATCH_CORNERS_AND_SIDES |
|---|---|---|---|---|
| 素材数（单过渡） | 16（对称可 6，README/jess） | 47（无边模式可 13） | ~16 但**同格取样** | 47 |
| 内角 | 有（code 7/11/13/14） | 有 | 有（但含糊，见下） | 有 |
| 边中点过渡 | 无需专门瓦：半块瓦贴边即成（code 3/5/10/12） | 需专门边瓦 | 需边瓦（该模式不含） | 有 |
| 单格岛 | 4 个 1/4 象限瓦拼菱形 | 专门的岛瓦 | 角匹配易出错 | 有 |
| 对角棋盘 | **两态可区分**（code 6 vs 9，无歧义） | 对角连通歧义需约定 | **同格角匹配的经典歧义**：两个同色对角邻居无法与错色区分 | 同左（靠 sides 位缓解） |
| 显示偏移 | **必须**半格（或 3/8，六角）；无偏移则方案不成立 | 不需要 | 不需要 | 不需要 |
| 碰撞/逻辑格 | 逻辑格干净（世界格），视觉派生；碰撞可挂两层图集 | 视觉=逻辑同格，但轮廓碰撞多边形不规则 | 同格干净 | 同格干净 |
| 取样成本/瓦 | 4 探测/显示瓦（jess："4 neighbours as opposed to 8"） | 8 邻域 | 4 角 | 8 邻域 |
| 逻辑格语义 | 每世界格一个地形 id，寻路/存档友好 | 每格一个瓦 mask | 同左 | 同左 |

要点展开：
- **表达力**：blob 47 的表达单位是「瓦片自身形状」，dual-grid 的表达单位是「格角的过渡面」。两者内角/边/岛全覆盖，但 dual-grid 的边界线天然落在世界格边线中点上（"The tiles align to the world grid"，README 优势条目），画凸圆角不受瓦内接形状限制（"perfectly rounded corners"）。
- **对角歧义归属**：歧义是「同格取样」方案（blob / Godot Match Corners）的问题；dual-grid 把取样点移到四角后，两种棋盘（code 6/9）是不同瓦，结构上消歧（第 3.4 节）。
- **偏移代价**：dual-grid 的代价集中在「显示层 ≠ 逻辑层」：渲染偏移半格、拾取/碰撞/Y-sort 都要处理两层关系（第 6、8 节证据）。blob 与 Godot 地形集无此代价，但付出素材与歧义代价。
- **碰撞格与逻辑格**：dual-grid 逻辑格即世界格，最干净；插件进一步建议碰撞放显示瓦、寻路放世界瓦（README Collisions）。blob 的碰撞若要贴合圆角轮廓必须逐瓦放多边形，逻辑格与视觉轮廓脱节。
- 取证来源：README.md（15 vs 47、rounded corners、align to world grid、references 列表）；jess-hammer/dual-grid-tilemap-system-godot README（GitHub API 取得，16/6 瓦、4 vs 8 邻域、DualGridTilemap.cs 结构同构：world TileMapLayer + display TileMapLayer + 16 硬编码规则）；Godot 官方文档 TileSet（TERRAIN_MODE_MATCH_CORNERS 等 3 种模式存在性）。**未取证**：Oskar Stålberg 2022 推文串原文（x.com 不可达，仅存 README 引用链接 https://x.com/OskSta/status/1448248658865049605 ）、DG Dilettante 视频/仓库、jess::codes 博文正文（jess.codes 超时，仓库 README 已取）。

---

## 10. 可迁移设计点（供 Lemon 自研 C++ 参考，按价值排序）

1. **素材索引=四角位编码，一套常量表三用**：16 瓦模板布局、运行时查表、自动配置 peering 等价数据共用同一张表（依据：3.2/3.3 节，`terrain_preset.gd:27-43` + `:286-291`）。Lemon 可让编辑器导入 16 瓦模板时直接按表生成瓦片元数据，杜绝素材与逻辑漂移。
2. **逻辑层为权威、显示层纯派生**：显示层可整体重建（`display.gd:130-134`）也可增量（`display_layer.gd:76-84`），任何缓存损坏都能全量重建自愈（依据：第 2/5 节）。
3. **增量闭包固定为 4 格**：改世界格 (x,y) → 只更新显示格 {(x,y),(x+1,y),(x,y+1),(x+1,y+1)}，用「路径反转」泛化到等距/六角而非硬编码方向（依据：第 5 节，`display_layer.gd:79-84` + `util.gd:20-21`）。
4. **规则 trie + 缺省回退 + 变体加权随机（按格哈希确定性）**：内存小于扁平 256 表、天然支持未注册地形与概率变体（依据：第 3.2/4 节，`terrain_layer.gd:66-89`；Random.tscn probability）。
5. **拖入即配置的自动化**：导入非透明 4×4 图集 → 自动建瓦元数据 + 自动写 16 瓦规则（依据：5b-d，`atlas_watcher.gd:59-69` + `terrain_preset.gd`）。Lemon 编辑器可复制这个「一次点击完成配置」的体验。
6. **逻辑瓦/显示瓦两套图集**：碰撞贴显示瓦、寻路与存档贴世界瓦 id（依据：README Collisions 节 + `display_layer.gd:47-53`；反例 #68）。
7. **显示偏移用渲染变换实现**：显示格与世界格共用整数坐标系，只差一个半格节点平移——拾取、换算、序列化都简单（依据：`display_layer.gd:33-35`）。
8. **规避：轮询兜底 + 版本兼容双路径**：`refresh_time` 0.02s 轮询、`godot_4_3_compatibility` 全量 xor 都是引擎事件不完善的补丁，且是 #33/#56/#10/#82 时序 bug 群的温床；Lemon 应单路径事件驱动 + 全量重建兜底（依据：`tile_map_dual.gd:11-15,66-73,162-167`）。
9. **规避：隐身 shader + 材质传播链**：ghost shader、display_material 复制、use_parent_material 警告占了主节点近 1/4 代码且引发 #19/#21/#34/#11 系列问题；Lemon 直接不渲染逻辑层即可（依据：`tile_map_dual.gd:105-147`、`ghost.gdshader`）。
10. **规避：多地形叠层语义**：透明叠层在两地形对角衔接处有已知视觉缺陷，且无自动合成（#32/#54/#77）；若 Lemon 需要 3+ 地形同层，应在设计期决定「地形等级 level（底层到顶层优先级）+ 每级一套 16 瓦 + 上层角探测下层」之类的规则，而不是复制本插件的手工叠层（依据：第 4 节）。


---

> 本档完。之二（§5b 绘制体验、§7 作者工作流、§8 能力边界与已知问题、未取证 / 存疑）见 [2026-11-28-tilemap-research-a2-dual-grid-authoring.md](./2026-11-28-tilemap-research-a2-dual-grid-authoring.md)。
