# M12 立项：精确排序 + 多层瓦片地图（批⓪ 设计定形，ADR-026 / ADR-027 落账）

- 日期：2026-11-27（用户拍板："都按推荐吧，先把文档落地"；其前两次拍板 = "那就还是通用做法"（排序）与设计稿 8 项待裁决"都按推荐"）
- 结论先行：**M12 立项，批⓪ done**——[ADR-026](../ADR/ADR-026-Sprite-Sort-Exact-Order.md)（排序改版 D1–D7）与 [ADR-027](../ADR/ADR-027-Tilemap-Layers.md)（多层瓦片 D1–D13，推翻 ADR-021 D5）落账，设计分册修订注记同批生效，设计稿四张定稿，排序 spike 报告落盘。**批① 待开工令**。引擎代码零入库（spike 已还原，补丁随报告保存）。

## 1. 经过

1. **tilemap 多层方案再分析**：纠正前一轮讨论的四个前提（E5 不是视口剔除；order 不能"插进去用"，同档位跨图集页按批哈希排；哨兵 `kNoTile` 必要；消费面以合并 walkable 为主）。用户选定"分层 + 编辑器图层行，不实体化"。
2. **设计稿第一版**（排序带模型：上下各 8 层、每层独占一个档位）出图。
3. **外部复审与核实**：复审 4 条 P0 逐条核实全部属实；另查出 7 处出入（如 `LEMON_TIME_EXTRACT` 探针不存在、`Migrate` 版本戳对 v3 无实际影响），并补出 3 个缺口（`td-autotile` 的空瓦是墙、空瓦格照样建渲染实例、图层固定 sortingLayer 0）。记录见 [批⓪ §4](../Plans/M12/2026-11-27-b0-design-and-kickoff.md)。
4. **排序为何不用通用做法**：查设计分册与 DevLog 确认——合批排序整体移植自 Luma 蓝本，orderTier 是 M8 批⑤ 为"跨页负序背景垫底"打的补丁，设计分册里没有对"先排序后合批"的评估；[G5](../Plans/M9/2026-11-26-q2-combat-scene-validation.md) 同根因。用户拍板改用通用做法。
5. **排序 spike**（[报告](../Reports/2026-11-27-sort-exact-spike.md)，`adff5a5`）：不开 Y 排序没有可测出的代价；开 Y 排序 5 万可见包 +0.9ms、常规 20 波 +0.27ms（断批 6 → 740 段）。第一轮数字因 spike 自身两处问题作废后重测。
6. **设计稿重做**：去掉排序带、层数上限、「段满」状态，加「按 Y 排序」勾选与排序改版小节。8 项待裁决用户拍板"都按推荐"。

## 2. ADR 要点

- **ADR-026**：规则 = sortingLayer → order → 并列稳定；实现 = 先排序后合段（orderTier 退出批键，桶序按层 / 最小 order / 哈希，全局稳定计数排序 + 快路径）；按 Y 排序 = `SpriteRenderer.flags` bit3，默认不勾；并列末位 = 池序；瓦片与精灵同规则。
- **ADR-027**：`TilemapData.layers[]` 原位演进；稳定 layerId；图层带普通 order，「实体」分隔线只是编辑器约定（线下自 −32768 起 +1、线上自 32767 起 −1）；哨兵 `kNoTile = UINT32_MAX`；碰撞合并；单层降级（碰撞层缺失 = 全可走）；StateHash 面；场景档 v3 与迁移；SDK 签名扩展（vtable 61 → 62）；编辑器交互；Undo 两轨。
- **ADR-021 修订注记**：D5 推翻；D1 排序句、D6 擦除落点、S1 `empty` 键、S2 段形状、S3 / S4 以 ADR-027 为准。

## 3. 设计分册修订注记（同批生效，均标「待实施」）

| 分册 | 注记 |
|---|---|
| 02 §1 | 排序行决策（ADR-026）：SortingLayer → order → 并列稳定；orderTier 退出；spike 数字 |
| 02 §3.1 | 排序键修订；「层 → 批键」次序与 orderTier 位域随实施移除 |
| 03 §3.2 | `SpriteRenderer.flags` bit3 ySort（零布局变化） |
| 03 §6 | tilemap 多层 + 哨兵（ADR-021 D5 推翻） |
| 04 §3 | `Lemon.Tilemap` 签名扩展 + `SpriteRenderer.YSort`；vtable 61 → 62 |
| 05 §7 | 多层编辑面（不新增面板）+「按 Y 排序」勾选行；擦除落点改哨兵 |
| 06 §2.2 | `.tileset` 的 `empty` 键降为遗留键 |
| 06 §3 | 场景 schemaVersion 2 → 3，`layers[]` 段形状，`Migrate` 版本戳逐级 |

## 4. 状态登记

[M12.md](../Plans/M12/M12.md) in-progress · [批⓪](../Plans/M12/2026-11-27-b0-design-and-kickoff.md) done · [08 §0/§2](../EngineDesign/08-Development-Roadmap.md) M12 行 · 设计稿 [`docs/TilemapLayers/`](../TilemapLayers/prototype-overview.svg) 四张定稿（生成器 `node docs/TilemapLayers/build-prototypes.mjs`）· [排序 spike 报告](../Reports/2026-11-27-sort-exact-spike.md)（含补丁）· WIP 更新。

## 5. 下一步

- **批① 精确排序**（待开工令）：建批文件、分解到文件级。开工第一步 = 先写跨页排序单测（A0 B1 A2 B3 → o0 o1 o2 o3），在现网上是红的，再改 `RenderableManager::Extract`。
- 批② 按 Y 排序在批① 之后可并行；批③ 数据面依赖批①。
- 实现批落地时补 03 / 05 / 06 的落地注与 Manual 15 / 04 修订（本批只加「待实施」修订注记）。
