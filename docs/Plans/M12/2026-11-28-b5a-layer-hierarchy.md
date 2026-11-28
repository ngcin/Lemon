# M12 批⑤a —— 编辑器图层面（一）：选择模型 + 层级「瓦片地图」组 + 拖序

Status: **机器面完成 ✅ 2026-11-28；D-⑤a 已追认 2026-11-28（[追认条目](../../DevLog/2026-11-28-m12-b5-d5ab-ratify.md)，零翻案）**（开批当日收口）。设计基准 = [ADR-027](../../ADR/ADR-027-Tilemap-Layers.md) D2/D3/D10/D11（图层身份、叠放序、编辑器交互、Undo 两轨），枢纽页 = [M12.md](./M12.md) §2 批⑤ / §4 验收映射。

> **拆分依据**：M12 §2 注「⑤ 为最大批，超限按 ⑤a（层级组 + 选择模型 + 拖序）/ ⑤b（图层条 + 检查器页 + 对话框 + smoke）拆分」。本文件 = ⑤a；⑤b 见 [2026-11-28-b5b-palette-inspector-smoke.md](./2026-11-28-b5b-palette-inspector-smoke.md)。
>
> **前置**：批③ 数据面（`layers[]` / 哨兵 / 逐层派生 / 合并 walkable / 场景 v3）与批④ 渲染碰撞消费面已机器面收口（2026-11-28）。
>
> **不在本批**：TilePalette 图层条 / 检查器图层页 / 新建删除清空对话框样式精修 / `--smoke-tile` 十项扩展（⑤b）。本批只做到「层级可选中、可排序、可开关，笔刷落到活动层」。
>
> **不变量**：面板集冻结（不新增面板）· 默认停靠布局不动 · 金回放零重录（编辑器面不入运行时/金档）· `Engine/` 零 diff · 场景 v3 形状不变。

## 1. 目标与出口判据

| # | 目标 | 机器面载体 |
|---|---|---|
| 1 | 图层选中态与实体选中互斥；活动层 = 笔刷目标（未选中回落首层） | EditorContext 单测 / `--smoke-tile` 活动层落笔断言（⑤b） |
| 2 | 层级树顶「瓦片地图」合成组 + 每层一行（名称 / 眼睛 / 锁 /「活动」徽标），无图不显示、搜索态不显示 | Hierarchy 绘制路径 + `--smoke-tile`「无图隐藏 / 组可见」断言（⑤b） |
| 3 | 层行拖序跨「实体」分隔线改 order（线下 −32768 起 +1 / 线上 32767 起 −1） | `TilemapLayerOps` 单测（顺序真值表 / 跨线 / 边界钳） |
| 4 | 新建 / 复制 / 重命名 / 删除 / 全部显示 / 全部解锁；非空删除弹确认报格数 | `TilemapLayerOps` 单测 + `--smoke-tile` 建层/复制/删除断言（⑤b） |
| 5 | 眼睛 = 持久化 `enabled`（结构轨 Undo）；锁 = 会话态（不落盘、不进 Undo） | 单测（锁不序列化 / enabled 入档）+ smoke 锁定挡笔刷（⑤b） |
| 6 | 绘制按活动层；擦除改哨兵恒可用；瓦片 Undo 记 layerId（多图层不再错层回写） | 单测（ApplyTileChanges 按层 / 跨层隔离）+ smoke 活动层落笔（⑤b） |

**本批绿点（⑤a 收口）**：构建零新增警告；`lemon-tests` 全绿（新增图层 ops 单测，**36,095** checks / +48）；`check_alignment` 全绿（686/686）；`--smoke-tile` 既有断言在哨兵/活动层改造后仍 PASS（三连）；`--smoke-tilemap` 仍 PASS；`Engine/` 零 diff。

## 2. T0 现况核对（2026-11-28 代码实测）

| # | 事实 | 行号证据 |
|---|---|---|
| 1 | 选择集只有实体；`ClearSelection` 只清实体 | `Editor/EditorContext.h:125-133`、`Editor/EditorContext.cpp:798-830` |
| 2 | Undo 双轨；瓦片轨闭包写死 `FirstLayer()` | `Editor/EditorContext.cpp:1037-1050` |
| 3 | Hierarchy 编辑态 = 根遍历平铺（无组头）；Play 态已有场景组先例 | `Editor/Panels/HierarchyPanel.cpp:201-234`、`:300-403` |
| 4 | 层行无 UI；F2/双击/Ctrl+D/Del 只对实体 | `Editor/Panels/HierarchyPanel.cpp:133-136`、`:498-517`、`Editor/App/EditorAppChrome.cpp:530-586` |
| 5 | 笔刷活动层写死首层；擦除 = `empty` 瓦且未定义时禁用 | `Editor/Panels/ViewportPanels.cpp:303-396`（307/316/335） |
| 6 | 新建图整图填 `empty` 瓦（D4 改为整图哨兵） | `Editor/Panels/TilePalettePanel.cpp:138-148` |
| 7 | `TilemapData` 已有 `LayerById/NewLayerId/LayerByName` 与合并 walkable 重导 | `Engine/ECS/Tilemap.h:97-154` |
| 8 | 场景 v3 写层 `id/name/tileset/order/collision/enabled/tiles` | `Engine/Serialization/SceneArchive.cpp:383-405` |
| 9 | 渲染逐层消费 `enabled/resolved/order`；order 变即重建 chunk | `Engine/Renderer/SceneExtractor.cpp:138-198` |
| 10 | `ResolveTilemap` 逐层解析、失败只降级该层 | `Engine/Assets/PlayCaches.cpp:267-347` |
| 11 | editor-core 已有纯逻辑先例（TileBrush）与单测链接 | `Editor/CMakeLists.txt:21-31`、`tests/CMakeLists.txt:29-32` |
| 12 | 基线：单测 36,047 / 回归 full 47/48（唯一红 = nsi makensis 环境） | [批④](./2026-11-28-b4-multilayer-render-collision.md) §3 |

## 3. 文件级分解（⑤a）

| 文件 | 改动 |
|---|---|
| `Editor/Layers/TilemapLayerOps.h/.cpp`（新，editor-core） | 纯逻辑：`AboveLayerCount` / `RebuildLayerOrders`（线下 −32768 起、线上 32767 起）/ `CreateLayer`（插到线下顶、整层哨兵）/ `DuplicateLayer`（源上方、名字唯一）/ `DeleteLayer` / `RenameLayer`（非空唯一 ≤63B）/ `MoveLayerBefore`（显式段）/ `MoveLayerToSide`（贴实体）/ `MoveLayerWithinSegment` / `SetLayerTileset`（越界格回落哨兵并计数）/ `ClearLayer`（整层哨兵 + chunk 代数） / `CountPainted` / `UniqueLayerName`（UTF-8 安全截断） |
| `Editor/EditorContext.h/.cpp` | 图层选中态 `selectedLayerId_`（0 = 无）+ `SelectLayer`（清实体选中）/ `SelectedLayerId` / `ActiveLayer` / `ActiveLayerId`（未选中回落首层）/ `LayerLocked` 会话锁集（换场景清）/ `SetLayerLocked`；`Select`/`ClearSelection` 互斥；`PushTilemapUndo` 增 layerId（闭包按 id 找层，缺失告警）；New/Open/ExitPlay 语义核对 |
| `Editor/Interaction/TileBrush.h/.cpp` | `PickTileAcrossLayers`（自顶向下、跳过停用/未解析层） |
| `Editor/Panels/ViewportPanels.cpp` | 活动层替代 `FirstLayer()`；锁定/停用/Play 时笔刷门控；擦除恒写 `kNoTile`；Undo 带 layerId；取色跨层切活动层 |
| `Editor/Panels/TilePalettePanel.cpp` | 新建图整图哨兵（D4）；擦除不再依赖 `empty` 键；删除「设为空瓦 / 清除空瓦」入口；活动层 tileset 为网格来源（图层条本体归 ⑤b） |
| `Editor/Panels/HierarchyPanel.cpp` + `BuiltInPanels.h` | 树顶「瓦片地图 (N)」组 + 层行（名称/眼睛/锁/活动徽标）· 无图隐藏、搜索态隐藏 · 单击选中、F2/双击重命名、Ctrl+D 复制、Del 删除 · 右键菜单（新建图层…/全部显示/全部解锁/重命名/复制/删除/移到实体之上/之下）· 拖序（行目标 + 分隔线上/下半区，跨线换段）· 新建图层对话框 · 非空删除确认（报格数）· Play 只读（眼睛/锁除外）· 组/行/分隔线 testhooks 矩形 |
| `Editor/App/EditorAppChrome.cpp` | `testhooks::SetEnabled` 覆盖 `smokeTile`（层行拖拽注入定位） |
| `Editor/Strings/{zh-CN,en}/hierarchy.json` | 层级组/层行/菜单/对话框/徽标/黄字提示 key 双语 |
| `tests/engine/EditorTests.cpp` | 图层 ops 单测：建/复/删/改名唯一/拖序真值表（同段/跨线/边界）/order 重算/越界回落/清空/锁不入档 |
| `Editor/CMakeLists.txt` | 挂 `Layers/TilemapLayerOps.cpp` |

### 3.1 实施勾销（2026-11-28）

- [x] ① `TilemapLayerOps` 纯逻辑 + 单测（36,095 checks；order 真值表 / 建复删 / 名字 / 越界 / 清空 / 跨层取色）
- [x] ② EditorContext 图层选中/活动层/会话锁 + 结构操作单一入口（建/复/删/改名/拖序/开关/清空/tileset）
- [x] ③ 层级「瓦片地图」组 + 层行（眼睛/锁/活动徽标）+ 拖序跨分隔线（真实注入）+ 右键菜单 + 建层/删除确认对话框
- [x] ④ 活动层笔刷 + 哨兵擦除 + 瓦片 Undo 记 layerId + 跨层取色
- [x] ⑤ i18n 双侧 + `check_alignment` 686/686 + 截帧自检（组/行/检查器页）
- [x] ⑥ 绿点：单测 **36,095** / ctest 4/4 / `--smoke-tile` 三连 / `--smoke-tilemap` / 金回放三档 / 回归 full **47/48**（唯一红 = nsi 环境） / `Engine/` 零 diff

## 4. 裁决点（D-⑤a）——已追认 2026-11-28（用户「都按推荐」，零翻案）

- **D-⑤a-1 拆批**：⑤ 超 2k 行上限，按 M12 预案拆 ⑤a（本文件）/ ⑤b。两段各自绿点，不混提交。
- **D-⑤a-2 分隔线可落点**：层行拖到「实体」分隔线时，上半区 = 移到实体之上段顶、下半区 = 移到实体之下段顶；行目标 = 插到该行之前并沿用该行段。跨线即换段并重算 order。
- **D-⑤a-3 活动层回落**：未选中任何层时，活动层 = 数组首层（保持批③/④ 编辑器行为）；「活动」徽标跟随有效活动层。
- **D-⑤a-4 新建层落点**：插到线下段顶部（紧贴实体）；复制层插到源层上方同段；删除后活动层回落同索引下一层，无则上一层，无则清空。
- **D-⑤a-5 锁的存储**：`EditorContext` 会话内 `unordered_set<layerId>`；换场景/New/Open 清空；删除层清该 id；不入场景、不进 StateHash、不进 Undo。
- **D-⑤a-6 擦除语义切换**：编辑器擦除一律写 `kNoTile`；`empty` 键只保留解析兼容，UI 入口移除（ADR-027 D4）。
- **D-⑤a-7 命名**：层名非空、≤63 UTF-8 字节、场景内唯一；重命名非法（空/重复）拒绝并告警；自动唯一名用 `base 2, base 3…`。
- **D-⑤a-8 order 重算**：任何数组序变化后按「线上段自上而下 32767−i、线下段自下而上 −32768+j」全量重算并落盘；order 检查器只读（⑤b）。

## 5. 风险与回退

| 风险 | 缓解 |
|---|---|
| 拖序跨线测试依赖 ImGui 拖放，头less 不稳定 | 纯逻辑单测钉 order 真值表；UI 拖放 smoke 用 testhooks 矩形 + 输入注入（⑤b），失败可退化为 ForTest 同路径调用并登记 |
| 旧档 order 不自洽（手编/外部工具） | 首次任何图层操作即全量重算；渲染仍按原 order，迁移不改画面 |
| 笔刷 Undo 旧记录（无 layerId） | 仓内记录均在栈内即时生成，无跨版本持久化；闭包签名切换不涉及旧档 |
| 层级面板万级实体性能 | 组头只加常数行；层行数小；实体路径与 clipper 不动 |

## 6. 复现命令

```bash
cmake --preset mac && cmake --build --preset mac
./build/mac/tests/lemon-tests
python3 Editor/Strings/check_alignment.py
./build/mac/Editor/lemon-editor --project "$(mktemp -d)" --smoke-tile --frames 140 --validate --no-reopen
./build/mac/Editor/lemon-editor --project "$(mktemp -d)" --smoke-tilemap --frames 240 --validate --no-reopen
```
