# 地形与 tilemap

单层瓦片地图 = **tileset 资产**（瓦格图 + 碰撞标志 + 自动瓦片表）+ **TilePalette 编辑器**
（五工具）+ 运行时 **chunk 烘焙渲染 / 碰撞钳制 / 流场导航**。设计依据见
[02 §3.3](../EngineDesign/02-Rendering-Vulkan.md)、[03 §6/§7](../EngineDesign/03-ECS-Runtime.md)、
[05 §7](../EngineDesign/05-Editor.md)、[06 §2.2](../EngineDesign/06-Asset-Pipeline-Out-of-Box.md) 与
[ADR-021](../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md)。

## 概念

- **tilemap = Scene 级单层网格**：宽/高/格大小 + 行主序瓦数组；值 = `.tileset` 的
  `tiles[]` 下标。随场景存档与换场清空，不新增 World 通道。
- **`.tileset` = 瓦片集资产**：每个瓦格 = sprite（GUID）+ solid（碰撞）+ group（自动瓦片组），
  可选空瓦（擦除落点）与 256 项自动瓦片映射表。
- **渲染**：按 16×16 chunk 烘焙精灵实例（路径 A），脏 chunk 增量重建，地形层垫底；
  编辑器与运行时同路径，所见即实机。
- **碰撞**：solid → 派生 `walkable`，Movement 对墙做轴分离滑墙；图外按墙处理。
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
- **擦除没反应**：tileset 未定义空瓦 → 瓦详情「设为空瓦」（自动瓦组瓦不能设空瓦）。
- **进 Play 画不了**：设计如此（只读）；Stop 后编辑。
- **怪不绕行**：检查 solid 标志与 NavGoal/NavBlocker 在场；打开流场箭头看场是否更新。
