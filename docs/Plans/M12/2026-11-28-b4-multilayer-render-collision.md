# M12 批④ —— 多层渲染与碰撞：三层叠放端到端 + 合并碰撞运行时 + 流场重建门控 + 多层成本

Status: **机器面完成 ✅ 2026-11-28**（开批 2026-11-28，同会话收口）；**D-④a–c 已追认 2026-11-28（[追认](../../DevLog/2026-11-28-m12-b1-b4-ratify.md)，零翻案）；真人观感 = 用户窗口**。设计基准 = [ADR-027](../../ADR/ADR-027-Tilemap-Layers.md) D5（碰撞合并）/ D12（性能），枢纽页 = [M12.md](./M12.md) §2 批④ / §4 验收映射。

> **前置**：[批③](./2026-11-28-b3-multilayer-data.md) 已落地 `layers[]` / 逐层解析 / 逐层 chunk 烘焙 / 合并 `walkable` / `collisionEpoch` / `NavSignature` 接碰撞面代数。本批不再改数据形状，只做端到端夹具、运行时门控验证与成本重测。
>
> **不在本批**：编辑器图层行 / 图层选中态 / 图层条 / 检查器图层页（批⑤）；哨兵擦除 UI 切换（批⑤）；视口外 chunk 跳过只在测量结果需要时做，否则登记不做的依据。
>
> **不变量**：金回放零重录 · bench-combat-50k 不回退（≥60fps）· 单层/无图路径逐位同 · 面板集冻结。

## 1. 目标与验收

| # | 目标 | 机器面载体 |
|---|---|---|
| 1 | 三层叠放端到端 | `--smoke-tilemap` 夹具升 v3 三层：Ground（绿，碰撞）/ Decor（蓝，非碰撞，瓦 solid=true）/ Top（橙，碰撞）——按层 order 像素叠放断言（ground-only 绿 / +decor 蓝 / +top 橙） |
| 2 | 合并可走性运行时验证 | 同一夹具：Decor 格 solid 但非碰撞 → 可走；Top 格 solid ∧ 碰撞 → 阻挡；Play 态 `WalkableWorld` 断言 + Movement 单测（非碰撞层不挡 / 碰撞层挡） |
| 3 | 流场只在碰撞面变化时重建 | Play 态真实 `NavigationSystem`：改 Decor 格（`RecomputeWalkableAt` 返回 false）后跨过摊销窗仍 `nav.rebuilds` 不变；改 Top 格真变（epoch bump）→ 下一窗重建 + `nav.walkable` 更新；单测同口径 |
| 4 | 多层成本重测 + 视口外 chunk 跳过决策 | 新 `lemon-bench-tilemap-layers`（headless：1/3/6 层 × 地图尺寸）：收敛帧数、烘焙总耗时、稳态每帧提取 cost、可见/总 chunk 比；按结果决定是否做视口外跳过并记 DevLog |
| 5 | 5 万容量对照 | bench-combat-50k（`LEMON_COMBAT_ACTIVE=50000`）同会话对照 ≥60fps；数字入 DevLog |

**实测（2026-11-28）**：96²×3 fill 27 帧 / 2.98ms，稳态提取 0.089ms、包级 0.83ms（视口剔除 0.53ms）；128²×3 fill 48 帧 / 7.25ms，1.93ms（1.35ms）；256²×3 fill 192 帧 / 86.2ms，9.87ms（5.55ms）。**决定：视口外 chunk 跳过本段不做**——目标规模省时 <1ms，不够抵消相机移动时 chunk 创建/销毁的抖动与 popping；触发条件与第一杠杆写入 ADR-027 D12 追记。bench-combat-50k 两跑 **15.52 / 15.59ms（64fps）**、`segs=4`。

## 2. 文件级分解

| 文件 | 改动 |
|---|---|
| `Editor/App/EditorAppSmokeTilemap.cpp` | 夹具升 v3 三层（3 图层 + 4 瓦 tileset）；新增 decor/top 像素断言；Play 态合并 walkable + 流场首建/非碰撞层不重建/碰撞层重建三段运行时断言；帧链 78/82/100/102/120 |
| `Editor/App/EditorApp.h` | `SmokeTilemapState` 增 `layerOk/navFlowOk/decorNoRebuildOk/collisionRebuildOk/navBaseRebuilds` |
| `Editor/App/EditorApp.cpp` | `--smoke-tilemap` 帧数下限文案同步（仍 ≥180） |
| `tests/engine/TilemapTests.cpp` | 新 `TestNavLayerCollisionGate`：非碰撞层改动 60 tick 零重建；碰撞层改动下一窗重建 |
| `tests/engine/GameplayTests.cpp` | 新 `TestVerifyMovementMergedLayers`：非碰撞层 solid 瓦不挡 / 碰撞层 solid 瓦挡 |
| `Samples/bench-tilemap-layers/main.cpp` + `CMakeLists.txt` | 多层 chunk 烘焙/稳态提取成本测量（headless，无窗口） |
| `Samples/CMakeLists.txt` | 挂 `bench-tilemap-layers` |
| `tools/editor-regression.sh` | smoke-tilemap 步骤描述更新（三层 + 流场门控；grep 断言不变） |
| `docs/` | 本批文件 · DevLog · M12.md / WIP.md / AGENTS.md 指针 |

## 3. 步骤与出口判据

- [x] ⓪ 批③ 收口基线登记（单测 36,036 / 回归 full 47/48 · 唯一红 = nsi makensis 环境）
- [x] ① `--smoke-tilemap` 三层夹具 + 像素叠放断言（Edit/Play/复原逐位同保持）
- [x] ② Play 态合并可走性 + 流场重建门控（非碰撞层不重建 / 碰撞层重建）
- [x] ③ Movement 合并层单测 + NavigationSystem 层门控单测（单测 36,047，+11）
- [x] ④ `bench-tilemap-layers` 测量：1/3/6 层 × 96²/128²/256²；决策 = 视口外 chunk 跳过本段不做（触发条件入 ADR-027 D12 追记）
- [x] ⑤ bench-combat-50k 同会话对照：15.5ms / **64fps** / `segs=4`（≥60）
- [x] ⑥ 核心门禁 + 全量回归：单测 36,047 / ctest 4/4 / 金回放三档 / smoke 两步 / bench 64fps；full 三跑 46/48（唯一常驻红 = nsi makensis 环境；另各撞一个已知抖动位 smoke-tile / smoke-drag / final-fps，三处隔离复跑均绿，09 §9 归因）
- [x] ⑦ 文档落账（DevLog · M12/WIP/AGENTS · ADR-027 D12 追记 · 02 渲染注）

## 4. 裁决点（D-④）——已追认 2026-11-28（[追认](../../DevLog/2026-11-28-m12-b1-b4-ratify.md)，零翻案）

- **D-④a `--smoke-tilemap` 夹具由 v2 单层升 v3 三层**。v2→v3 迁移的端到端覆盖由 smoke-td（td-test 旧档）与迁移单测继续承担；本夹具专测三层叠放/合并/流场门控。
- **D-④b 流场门控的运行时变更走数据面**（直接改 `layer.tiles` + `RecomputeWalkableAt`），不经编辑器笔刷——笔刷活动层归批⑤；本批验证的是引擎消费面。
- **D-④c 视口外 chunk 跳过本段不做**（`bench-tilemap-layers` 实测）：96²×3 稳态准备 0.83ms / 128²×3 1.93ms（视口剔除后 1.35ms）/ 256²×3 9.87ms；目标规模省时 <1ms，不够抵消相机移动时 chunk 创建/销毁的抖动与边界 popping。首铺帧数随层数线性（4 chunk/帧）是更早的边界；触发条件（已烘瓦数 > 64k 或准备段 > 2ms/帧）与第一杠杆（预算 4×层数，上限 16）记入 [ADR-027 D12 追记](../../ADR/ADR-027-Tilemap-Layers.md)。**订正（2026-11-28 追认时）**：追记原把两个触发条件指向同一第一杠杆，已改为按条件分别对应——瓦数超限时放大预算（只缩短首铺）；稳态准备段超限时做视口外 chunk 跳过准备段（128²×3 省 0.58ms / 256²×3 省 4.32ms）。本条「本段不做」的决定不变。

## 5. 风险与回退

| 风险 | 缓解 |
|---|---|
| 三层夹具改变既有像素断言 | 保留原 ground/wall/marker 采样点与颜色；新增点只加不改 |
| Play 态改层导致 Edit-vs-Play 逐位同断言失败 | Play 捕获固定在运行时变更之前（f78）；变更段不参与像素对照 |
| 流场摊销窗导致「不重建」假绿 | 非碰撞层检查点放在首建后 ≥15 tick（f100），碰撞层检查点放在变更后 ≥15 tick（f120） |
| 多层成本测量引入新可执行体 | headless（无窗口/GPU），只链接 lemon-engine；不进回归链，数字入 DevLog |
| bench-combat-50k 环境噪声 | 同会话交错对照，非绝对基线；负载高时按批① 口径只读同会话差值 |

## 6. 复现 / 测量命令

```bash
cmake --build --preset mac && ./build/mac/tests/lemon-tests
./build/mac/Editor/lemon-editor --project "$(mktemp -d)" --smoke-tilemap --frames 240 --validate --no-reopen
./build/mac/Samples/bench-tilemap-layers/lemon-bench-tilemap-layers --layers 1 --w 128 --h 128 --frames 300
./build/mac/Samples/bench-tilemap-layers/lemon-bench-tilemap-layers --layers 3 --w 128 --h 128 --frames 300
LEMON_NO_ACTIVATE=1 LEMON_COMBAT_ACTIVE=50000 \
  ./build/mac/Editor/lemon-editor --project demo/combat-test \
  --scene "$PWD/demo/combat-test/Scenes/CombatL.scene" --bench-scene --frames 1800
tools/editor-regression.sh full    # 46/48；唯一常驻红 = nsi makensis 环境
```
