# M14 批⓪ —— 瓦片地图创作体验升级：设计定形与双网格 spike

Status: **机器面 ✅ 2026-11-28**（文档 + 双网格 spike 完成；引擎与编辑器代码零入库）——**观感确认 ✅ 2026-11-29**（用户：先这样，UI 接入时再精修）；待基线走查回写后收批；批① 开工令另待用户明示（2026-11-29 设计讨论结论：调整计划、先不开批①，见 D-⓪-5/6/7）

## 1. 目标与范围

**目标**：把调研与决策落成文档基线；用 spike 让用户在动工前确认双网格观感（D4）。批⓪ 出口的机器面 = 文档 + spike（[ADR-029 D10](../../ADR/ADR-029-Dual-Grid-Terrain-Layers-And-Sheet-Tilesets.md)）；批① 开工令 = 用户确认 spike 观感。

**不做清单（不在本批）**：引擎与编辑器代码；设计分册修订（随批①②③落地注）；提交（提交由用户下令）。

## 2. 任务清单

| # | 任务 | 载体 | 状态 |
|---|---|---|---|
| ① | 五报告归档（A、C2 各拆两份，共七档）+ 调研总纲 | `docs/Reports/2026-11-28-tilemap-research-*.md` + [调研总纲](../../Reports/2026-11-28-tilemap-authoring-research.md) | ✅ 2026-11-28 |
| ② | ADR（决策 D1–D10 / 落地 S1–S4 权威文本） | [ADR-029](../../ADR/ADR-029-Dual-Grid-Terrain-Layers-And-Sheet-Tilesets.md)（+ [ADR-021](../../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md) / [ADR-027](../../ADR/ADR-027-Tilemap-Layers.md) 修订注记） | ✅ 2026-11-28 |
| ③ | 里程碑枢纽页与本批文件 | [M14.md](./M14.md) + 本文件 + [走查清单](./2026-11-28-walkthrough-m14-b0.md) | ✅ 2026-11-28 |
| ④ | 双网格 spike（离线合成，不进引擎） | [双网格 spike 报告](../../Reports/2026-11-28-dual-grid-spike.md) | ✅ 2026-11-28 |
| ⑤ | 用户窗口 = 观感确认 + 基线走查 | [走查清单](./2026-11-28-walkthrough-m14-b0.md)，回写 `docs/DevLog/YYYY-MM-DD-acceptance-m14-b0.md` | 待用户窗口（依赖 ④） |

## 3. 双网格 spike 规格摘要

- **测试图**：48×32 格、16px 瓦、地形栈 = 草（等级 2）– 土（1）– 水（0）。
- **三种风格**：像素斜切 / 圆角 / 直角方块（同数据三种渲染样例，供 N1–N8 观感裁决）。
- **四角编码**：bit0 = 左上、bit1 = 右上、bit2 = 左下、bit3 = 右下；显示格 (vx,vy) 的四角取世界格 (vx−1,vy−1) / (vx,vy−1) / (vx−1,vy) / (vx,vy)（A 之一 §3.1 同款）。
- **像素位置**：显示格 (vx,vy) 左上像素 = ((vx−0.5)·T, (vy−0.5)·T)，T = 瓦边长（半格偏移，A 之一 §2 SQUARE offset 同款）。
- **Lemon 标准 16 瓦布局** = TileMapDual 'Standard' 排列：空瓦 (0,3)、满瓦 (2,1)（A 之一 §1/§3.3 同款）。
- **留档口径**：spike 脚本不留库、patch 随报告留档（D-⓪-2，[M12 排序 spike 先例](../../Reports/2026-11-27-sort-exact-spike.md)，patch 同目录 `2026-11-27-sort-exact-spike.patch`）。

## 4. 裁决点

| 编号 | 决策 | 结论/推荐 | 状态 |
|---|---|---|---|
| D-⓪-1 | 五决策点 D1–D5（双网格主干 / 地形栈 / 地形层入档 / 先 spike / 首批工具范围） | 按推荐 | **用户已拍 2026-11-28**（权威文本 = ADR-029） |
| D-⓪-2 | spike 脚本不留库、patch 随报告留档 | 按推荐（M12 排序 spike 先例） | 待随走查追认 |
| D-⓪-3 | 报告归档拆分口径（A、C2 各拆两份；前缀 `2026-11-28-tilemap-research-`，后缀 a1/a2/b1/b2/c1/c2a/c2b） | 按推荐（`docs/README.md` 30KB 口径） | 待随走查追认 |
| D-⓪-4 | 双网格观感结论（走查清单 N1–N8） | 先这样——观感通过，UI 接入时再精修 | **用户确认 2026-11-29**；N1–N8 逐项记录随基线走查回写；批① 开工令另待用户明示 |
| D-⓪-5 | 新增独立阻挡层（逐格阻挡、编辑器笔刷、运行时成批写接口、prefab 脚占地自动写）；「运行时改图」不做项的阻挡部分放开 | 按 [设计讨论 DevLog](../../DevLog/2026-11-29-m14-design-discussion.md) | **用户拍板 2026-11-29**（ADR-029 D11） |
| D-⓪-6 | 静态装饰 = 瓦片图章（两层法），带玩法 / 运行时生成的物件 = prefab；图章笔刷提级为批⑤ | 同上 | **用户拍板 2026-11-29**（ADR-029 D12 / D13） |
| D-⓪-7 | 运行时写地形 / 瓦片、分块加载、按格移动、长方形格 = 触发登记 | 同上 | **用户拍板 2026-11-29**（先按静态地图做） |

## 5. 本批落下的文件

- 报告：[调研总纲](../../Reports/2026-11-28-tilemap-authoring-research.md) + 七档归档（见总纲 §2 索引表）；[双网格 spike 报告](../../Reports/2026-11-28-dual-grid-spike.md)
- ADR：[ADR-029](../../ADR/ADR-029-Dual-Grid-Terrain-Layers-And-Sheet-Tilesets.md)；修订注记 = [ADR-021](../../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md) / [ADR-027](../../ADR/ADR-027-Tilemap-Layers.md)
- 计划：[M14.md](./M14.md) + 本文件 + [走查清单](./2026-11-28-walkthrough-m14-b0.md)

## 6. 出口

- 用户观感确认（D-⓪-4，N1–N8 逐项有结论）+ 基线走查回写 `docs/DevLog/YYYY-MM-DD-acceptance-m14-b0.md`；
- D-⓪-2/3 随走查追认；文档互链无死链（spike 报告已回链）。
