# M12 批⓪ —— 精确排序 + 多层瓦片地图：设计定形与开工

Status: done ✅ 2026-11-27（文档面：[ADR-026](../../ADR/ADR-026-Sprite-Sort-Exact-Order.md) / [ADR-027](../../ADR/ADR-027-Tilemap-Layers.md) 落账（用户拍板「都按推荐」）+ 02/03/04/05/06 修订注记 + 设计稿四张定稿 + [排序 spike 报告](../../Reports/2026-11-27-sort-exact-spike.md)；引擎代码零入库。批① 待开工令，枢纽页 = [M12.md](./M12.md)）

> 看图：[总览与叠放模型](../../TilemapLayers/prototype-overview.svg) · [层级面板](../../TilemapLayers/prototype-hierarchy.svg) · [瓦片面板](../../TilemapLayers/prototype-tile-palette.svg) · [检查器图层页](../../TilemapLayers/prototype-inspector-layer.svg)（浏览器打开；改图 = 改 [生成器](../../TilemapLayers/build-prototypes.mjs) 后在仓库根跑 `node docs/TilemapLayers/build-prototypes.mjs`。生成器零依赖，色板与尺寸取 `Theme.h` 真值，先例 = `docs/AssetBrowser/build-prototypes.mjs`）。

## 1. 目标与范围

**起因**：用户要给 tilemap 加多层（一套 tileset 不够用：地面、装饰、碰撞、天气要分开画、分开管）。分析中发现真正的拦路虎是排序契约——同档位跨图集页的精灵先后由批哈希定，图层要垫在实体下或盖在实体上就必须独占实体到不了的档位。用户追问后拍板采用通用做法（先排序后合批），并以排序 spike 出数确认可行。

**目标**

1. 精灵跨图集页严格按 order 排；另给精灵一个可选的「按 Y 排序」，兑现 G5。
2. 一张瓦片地图可以有多个图层，每层独立 tileset、碰撞开关、启用开关、叠放位置。
3. 图层在编辑器里是层级面板的一行，不是实体；选中即可画、可停用、可锁定、可拖动换位。
4. 「未画」成为独立状态，擦除在任何 tileset 上都可用；某层故障只降级该层。

**范围**：渲染器排序（`RenderableManager::Extract`）、`SpriteRenderer` 一个标志位、`TilemapData` 及其序列化 / 哈希 / 解析 / SDK 面、编辑器的 Hierarchy / TilePalette / Inspector 三处。

**不做清单**：图层实体化 · 逐格碰撞覆写 · 运行时改图 API · 图层选 sortingLayer · 图层与精灵按 Y 混排 · 命名排序图层 · 粒子并入排序 · 图集打包分组工具 · 碰撞覆盖视图。

**一页纸**

| | 现状 | 新设计 |
|---|---|---|
| 排序 | sortingLayer → 档位 → 批哈希 → order → 创建序；跨页不听 order | sortingLayer → order → 并列稳定；先排序后合段 |
| 按 Y 排序 | 没有 | 精灵渲染器勾选，默认不勾；order = 世界 Y |
| 瓦片层数 | 一层 | 不限；没有排序带 |
| 图层叠放 | 地形固定垫底（档位 8） | 普通 order；编辑器用「实体」分隔线维护取值 |
| 擦除 | 依赖 tileset 的空瓦，没有就禁用 | 写「未画」哨兵，恒可用 |
| 空格成本 | 空瓦格照样建渲染实例 | 未画格不建实例 |
| tileset 缺失 | 整图不渲染不碰撞 | 只降级该层 |
| 图层引用 | 不适用 | 稳定 layerId，脚本按名解析 |
| 编辑器 | 看不到图层 | 层级图层行 + 瓦片面板图层条 + 检查器图层页 |

## 2. 决策摘要

权威文本在两份 ADR，这里只列一句话版。

**[ADR-026 排序改版](../../ADR/ADR-026-Sprite-Sort-Exact-Order.md)**：D1 规则 = sortingLayer → order → 并列稳定 · D2 先排序后合段，orderTier 退出批键，带快路径 · D3 按 Y 排序 = `flags` bit3，默认不勾 · D4 并列末位 = 池序 · D5 瓦片与精灵同规则 · D6 不变项 · D7 验收门禁。

**[ADR-027 多层瓦片地图](../../ADR/ADR-027-Tilemap-Layers.md)**：D1 `TilemapData.layers[]` 原位演进 · D2 稳定 layerId · D3 图层带普通 order，分隔线是编辑器约定 · D4 哨兵 `kNoTile` · D5 碰撞合并 · D6 单层降级 · D7 StateHash · D8 场景档 v3 与迁移 · D9 SDK 面 · D10 编辑器交互 · D11 Undo · D12 性能 · D13 不做清单。

## 3. 设计稿

四张 SVG，生成器一处维护。设计点编号 U1–U20、待裁决编号 R1–R9 的落点见 [ADR-027「设计稿裁决落点」](../../ADR/ADR-027-Tilemap-Layers.md)。

| 图 | 内容 |
|---|---|
| 总览 | 三处改动在默认布局里的位置；叠放模型与排序规则；排序改版 spike 数据表；精灵渲染器的「按 Y 排序」勾选 |
| 层级 | 「瓦片地图」组与层行；右键菜单；拖序跨分隔线；重命名；新建 / 删除对话框；迁移态；Play 态 |
| 瓦片面板 | 顶部图层条；工具只作用于活动层；锁定 / 停用黄字；新建表单不变 |
| 检查器 | 图层页字段表；tileset 缺失；场景内有按 Y 排序的精灵；清空确认 |

设计稿经过一轮重做：第一版按排序带画（上下各 8 层、「段满」状态），排序规则定为精确排序后全部去掉。

## 4. 复审与核实记录（2026-11-27）

设计稿第一版经外部复审，用户要求逐条核实。结果：

- **四条 P0 全部属实**：排序带与实体撞带（tier 16 就是默认实体带）；删除 / 复制会移位数组下标而脚本按下标引用；单图 tileset 失败 = 整图不渲染不碰撞；Play 态切眼睛与 R1 表述冲突、缺渲染失效键。
- **七处出入**：`LEMON_TIME_EXTRACT` 探针在仓库里不存在；「新建瓦片地图入口」设计稿里有；「现状缺口列了无碰撞覆盖」不在稿里；取色命中锁定层的黄字提示稿里已有；「R3 命中数」取色不写格；`Migrate` 版本戳对 v3 无实际影响（v1 档不带 tilemap 段）；《妖潮渡劫》需重编未核实（后由用户确认该工程将重做）。
- **核实中补出三个缺口**：`td-autotile` 的空瓦是墙，哨兵会改变 TD 作者流程（→ ADR-027 D4）；空瓦格照样建渲染实例（→ ADR-027 D12）；图层固定 sortingLayer 0（→ ADR-027 D3）。

## 5. 微验证 T1：排序 spike

结论：可行。数字与复现步骤见 [报告](../../Reports/2026-11-27-sort-exact-spike.md)，补丁同目录。

| 场景 | 现状 | 精确排序，Y 排序关 | 精确排序 + Y 排序 |
|---|---|---|---|
| CombatL 5 万怪（56,628 可见包） | 16.41 / 16.52ms | 16.64ms | 17.31 / 17.49ms |
| Combat 正常 20 波（5,748 可见包） | 5.45–5.49ms | — | 5.62–5.84ms |

第一轮数字作废：spike 把全局排序叠在旧的桶内排序上（重复排序），朴素档又用 16 位桶摘要当桶身份（并列交错成 220 段）。修正后重测。

spike 没覆盖、留给实现批的：多 sortingLayer、编辑器双视口、多图集页交错的最坏情况、同 Y 密集场的闪烁检查。

## 6. 批次与验收

见 [M12.md §2 / §4](./M12.md)。关键链 ⓪ → ① 精确排序 → ③ 数据面 → ④ 渲染与碰撞 → ⑤ 编辑器 → ⑥ 收口；② 按 Y 排序在 ① 之后可并行。

## 7. 本批落下的文件

- ADR：[ADR-026](../../ADR/ADR-026-Sprite-Sort-Exact-Order.md)、[ADR-027](../../ADR/ADR-027-Tilemap-Layers.md)、[ADR-021 修订注记](../../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md)
- 设计分册修订注记：[02](../../EngineDesign/02-Rendering-Vulkan.md) §1/§3.1、[03](../../EngineDesign/03-ECS-Runtime.md) §3.2/§6、[04](../../EngineDesign/04-CSharp-Scripting.md) §3、[05](../../EngineDesign/05-Editor.md) §7、[06](../../EngineDesign/06-Asset-Pipeline-Out-Of-Box.md) §2.2/§3
- 路线图：[08](../../EngineDesign/08-Development-Roadmap.md) §0/§2 M12 行
- 报告：[排序 spike](../../Reports/2026-11-27-sort-exact-spike.md)（含补丁）
- 设计稿与生成器：[`docs/TilemapLayers/`](../../TilemapLayers/build-prototypes.mjs)
- 事件流水：[立项 DevLog](../../DevLog/2026-11-27-m12-kickoff-design.md)
