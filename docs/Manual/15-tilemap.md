# 地形与 tilemap

瓦片地图 = **tileset 资产**（瓦格图 + 碰撞标志 + 自动瓦片表）+ **TilePalette 编辑器**
（五工具）+ **多图层管理**（层级树 + 检查器图层页）+ 运行时 **chunk 烘焙渲染 / 碰撞钳制 /
流场导航**。设计依据见 [02 §3.3](../EngineDesign/02-Rendering-Vulkan.md)、
[03 §6/§7](../EngineDesign/03-ECS-Runtime.md)、[05 §7](../EngineDesign/05-Editor.md)、
[06 §2.2](../EngineDesign/06-Asset-Pipeline-Out-of-Box.md) 与
[ADR-021](../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md)。

## 概念

- **tilemap = Scene 级网格**：宽/高/格大小 + **多层**（M12 批③ 起）——每层独立
  tileset / order / 碰撞开关 / 启用开关；层内值 = `.tileset` 的 `tiles[]` 下标
  （未画 = 哨兵 `kNoTile`）。随场景存档与换场清空，不新增 World 通道。
- **`.tileset` = 瓦片集资产**：每个瓦格 = sprite（GUID）+ solid（碰撞）+ group（自动瓦片组），
  可选空瓦（遗留兼容）与 256 项自动瓦片映射表。
- **渲染**：按 16×16 chunk 逐层烘焙精灵实例（路径 A），脏 chunk 增量重建；层 order
  参与精灵排序，地形垫底条款由 [ADR-027](../ADR/ADR-027-Tilemap-Layers.md) 接管；
  编辑器与运行时同路径，所见即实机。
- **碰撞**：solid → 派生 `walkable`（多层合并：一格可走 = 所有参与碰撞且启用的层在
  该格都非 solid），Movement 对墙做轴分离滑墙；图外按墙处理。
- **导航**：`FlowFollower` 沿 4 邻域 BFS 积分场移动，`NavGoal` 定目标，`NavBlocker` 动态阻挡。

## `.tileset` 资产

| 键 | 含义 |
|---|---|
| `schemaVersion` | 格式版本（当前 1） |
| `name` | 显示名 |
| `cell` | `[宽, 高]` 像素；格宽高可不等（编辑器新建默认 32×32） |
| `tiles` | 瓦格数组：`sprite`（GUID 16 位 hex）/ `solid` / `group` |
| `empty` | 可选：空瓦下标（擦除工具写它；自动瓦组瓦不能当空瓦） |
| `autotile` | 可选：`group` + `maskToTile[256]`（8 位邻居掩码 → 瓦下标） |
| `sheet` | 可选：整图瓦片集声明 `{ "sprite": "<图集 GUID>" }`——瓦 i 对应图集第 i 格（行优先）；此时 `tiles[].sprite` 必须全是该图集，格宽高取图集的切片设置（单一真源） |
| `terrains` | 可选：地形定义数组，每项 `{ id, name, level, blocking, tiles[16] }`——`id` ≥ 1 且集内唯一（0 保留 = 未设置），`tiles` 下标 = 四角编码（bit0 左上 / bit1 右上 / bit2 左下 / bit3 右下） |

```json
{
  "schemaVersion": 1,
  "name": "td-gfx",
  "cell": [32, 32],
  "tiles": [
    { "sprite": "7e58000000000001", "solid": false, "group": 0 },
    { "sprite": "7e58000000000002", "solid": true,  "group": 0 }
  ]
}
```

写盘键序固定、往返逐字节稳定；坏 JSON / 缺字段 / 坏 GUID = Console 红字 +
地形不渲染不碰撞（TilePalette 显示「未解析」提示）。

## 从图集新建瓦片集（整图瓦片集）

一张图集 + 网格参数 = 一个按格显示的瓦片集，不必一瓦一张 PNG。

1. 把图集（PNG）导入资源库。
2. 「资源 → 新建瓦片集…」（或资源面板「新建 ▾ → 新建瓦片集…」）：选图集、填格宽 / 格高（图集已切片时沿用既有网格，只读）。名称默认跟随图集文件名。
3. 图集恰为 4×4 时可勾「识别为标准 16 瓦布局」：编辑器按 TileMapDual 'Standard' 排列识别（空瓦在左下角格、满瓦在第 3 行第 3 列），并做两项体检（空瓦格全透明、满瓦格全不透明）；通过则写入一条地形定义，不通过则仍建瓦片集、不建地形定义（提示手动指定）。
4. 创建后自动打开 TilePalette：调色板按图集列数成网格显示，点格即选中该格为当前笔刷瓦。

地形定义可在 TilePalette 的「地形」折叠组里维护：添加 / 删除、名称 / 等级 / 阻挡、「识别为标准布局」（可设起点格）、点某个码的缩略槽再点调色板中的格 = 手动指定该码用哪一瓦（Esc 取消）。本版只落定义；用地形直接画地图（地形笔 / 自动过渡）归后续版本。

对瓦片集的每次修改（碰撞 / 组 / 换贴 / 地形）都可撤销（Ctrl+Z / Ctrl+Y）；撤销回退的是瓦片集文件内容，不影响场景的「未保存」标记。

样例：`Samples/Assets/sheet-grass/`（程序化 4×4 圆角草地，16px；`node tools/gen-sheet-tileset.mjs` 重生成）。

## 用 TilePalette 画地图

**打开**：AssetBrowser 双击 `.tileset` → TilePalette 面板（预停靠 Inspector 右栏）。
场景还没有地图时先在面板里「新建 Tilemap」（宽高 1–1024，格 1–256；一个场景一张）。

| 工具 | 行为 |
|---|---|
| 选择 | 不落笔，操作实体/gizmo（画完切回它才能点实体） |
| 笔刷 | 左键拖动连续落瓦 |
| 矩形 | 拉框一次填满 |
| 洪水 | 点一格，填满与它**同瓦值**的 4 邻接连通区域（不同瓦值即边界） |
| 取色 | 点场景格取该瓦，取完直接可画 |
| 擦除 | 写空瓦；相邻自动瓦同时重算 |

- 落笔在 **SceneView**：左键绘制；右键/中键/Space+左键平移不落笔。
- 一次拖拽 = 一条 Undo（Ctrl+Z / Ctrl+Y），笔画按区域差分合并。
- 瓦详情可改 **贴图（换精灵）**、**碰撞（solid）**、**组（group）** 与 **设为空瓦**；
  写盘走 `.tileset` 原子写 + 资产 Rescan，不进场景 Undo。
- **添加瓦片类型**（M9 S2）：瓦格网格末尾的「**+**」格 → 表单里选精灵（下拉或从
  资源面板**拖入**）、按需勾碰撞/填组 → 「添加」；从资源面板直接**拖 sprite 到网格**
  = 快速追加（默认不碰撞、组 0）。新瓦只追加到**末尾**（已有地图按瓦片号引用，
  中段插删会移位改图——因此不做插入/删除），添加后自动选中、立即可画。
  同一张图可建多个瓦类型（如同款透明贴图配「可走 + 墙」两种）。
- 面板开关「显示流场箭头」：编辑态画预览场，Play 态画系统场（需场景有 NavGoal）。
- **Play 中只读**：停止后才能继续编辑。

## 多图层（M12 批③–⑥）

- **层级树**：顶部「瓦片地图」合成组 + 每层一行——眼睛 = 启用（持久化；停用层不渲染、
  不碰撞、不取色）、锁 = 会话态（不入档；挡笔刷）、拖序即改叠放序；「实体」分隔线
  之上 = 盖在实体上、之下 = 垫在实体下。单击层行 = 选中 = 活动层 = 笔刷目标；
  建层 / 复制 / 删除 / 跨层取色 / 改层 tileset 都在此完成。
- **检查器图层页**：选中层行后 Inspector 显示——名称、位置（实体上/下）、顺序（order）、
  启用、tileset；信息行 =「图层 i / N · 自上而下第 i 层 · order · 实体上/下」。
  场景存在按 Y 排序精灵时信息行下多一行「**{0} 个精灵按 Y 排序（order = 世界 Y）**」
  （只统计启用且勾选按 Y 排序的精灵；为 0 不显示——见
  [ADR-026 D3](../ADR/ADR-026-Sprite-Sort-Exact-Order.md) 与
  [精灵组件](04-components.md)）。
- **旧档迁移**：schemaVersion 2 单层档打开即升 3（单层 → `layers[0]` Ground），画面
  与碰撞不变。
- 设计与落地进度：[ADR-027](../ADR/ADR-027-Tilemap-Layers.md)、
  [05 编辑器落地注](../EngineDesign/05-Editor.md)、[M12](../Plans/M12/M12.md)。

## 自动瓦片（47 变体）

- `group` 相同的相邻瓦视为连通；按 8 位邻居掩码查 `maskToTile[256]`，映射到
  47 类等价变体（角落 / 边缘 / 外角 / 内角 / 孤岛）。
- 落笔只重算落点 3×3 邻域；擦除同样触发；图外邻居 = 不连通。
- tileset 应提供完整 47 变体组；缺变体时按表值渲染，边界会露接缝。
- 算法与等价类规则见 [05 §7](../EngineDesign/05-Editor.md) 与 [ADR-021](../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md)。

## 碰撞与流场

- solid 瓦派生 `walkable`；Movement 对墙轴分离滑墙（沿墙滑行，不穿墙）。
- `FlowFollower`（speed）= 跟随流场；`NavGoal`（零字段）= 目标，多目标多源 BFS；
  `NavBlocker`（零字段）= 动态阻挡，阻挡格不产场。
- 流场重建摊销 ≤4 次/秒（60Hz 下间隔 ≥15 tick）；场景无 NavGoal = 无场早退，零成本。
- 千怪性能口径 = `bench-td-flow`（1000 follower @64×64，Navigation 净时 ≤2ms/帧）；
  实测数字见 [DevLog](../DevLog/) 与 [M9 批⑤](../Plans/M9/2026-11-09-b5-flowfield.md)，手册不复载。

## 脚本查询（C#）

```csharp
if (Lemon.Tilemap.TryGetInfo(out int w, out int h, out int cell)) {
    int tile = Lemon.Tilemap.GetTile(3, 4);       // tileset 下标；-1 = 越界或无图
    bool walk = Lemon.Tilemap.IsWalkable(3, 4);   // solid 派生；无图/未解析 = true
    Lemon.Tilemap.CellToWorld(3, 4, out float wx, out float wy); // 格中心世界坐标
}
```

- 只读门面，作用域 = 脚本所在场景；运行时改图 API 不做（编辑走 TilePalette）。
- 降级：无图/未解析 → `TryGetInfo` 为 false、`GetTile` = -1、`IsWalkable` = true
  （与引擎碰撞旁路口径一致）。
- 坐标：行主序，Y 向下，世界原点 = 图左上角；`CellToWorld` 返回格中心。

## 常见问题

- **地形不显示**：tileset 缺失或坏档 → Console 红字；确认 `.tileset` 在项目内且
  sprite GUID 有效。
- **瓦格网格里没有想要的瓦**：网格末尾「+」添加（见上节）；组（group）= 自动瓦
  连通分组，手动瓦保持 0 即可。
- **擦除没反应**：擦除写「未画」哨兵（恒可用，M12 批⑤ 起不再依赖空瓦键）；确认活动层
  选对、目标层未被锁定。
- **进 Play 画不了**：设计如此（只读）；Stop 后编辑。
- **怪不绕行**：检查 solid 标志与 NavGoal/NavBlocker 在场；打开流场箭头看场是否更新。
