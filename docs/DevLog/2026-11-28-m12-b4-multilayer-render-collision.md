# 2026-11-28 — M12 批④ 多层渲染与碰撞：三层叠放夹具 + 合并碰撞运行时 + 流场重建门控 + 多层成本

Status: **机器面完成 ✅ 2026-11-28**（开批 2026-11-28，同会话收口）。D-④a–c 已追认 2026-11-28（零翻案；[追认条目](./2026-11-28-m12-b1-b4-ratify.md)）；真人观感 = 用户窗口。关联：[ADR-027](../ADR/ADR-027-Tilemap-Layers.md)（D5 / D12）· [批文件](../Plans/M12/2026-11-28-b4-multilayer-render-collision.md) · [M12.md](../Plans/M12/M12.md) · [批③ DevLog](./2026-11-28-m12-b3-multilayer-data.md) · [02 §1/§3.1](../EngineDesign/02-Rendering-Vulkan.md)

## 1. 做了什么

批③ 已把数据面（`layers[]` / 哨兵 / 合并 walkable / `collisionEpoch` / 逐层 chunk）打通；本批不加数据形状，补三件消费面的机器证：

1. **三层叠放端到端夹具**：`--smoke-tilemap` 由 v2 单层升 v3 三层（Ground/Decor/Top）——像素链验证逐层 order、合并可走性验证「非碰撞层 solid 瓦不挡 / 碰撞层挡」。
2. **流场重建门控运行时验证**：Play 态真实 `NavigationSystem` —— 改非碰撞层后跨过 15 tick 摊销窗零重建；改碰撞层后下一窗重建且 `nav.walkable` 快照同步。单测同口径（`TestNavLayerCollisionGate`），另补 Movement 合并层单测（`TestVerifyMovementMergedLayers`）。
3. **多层成本重测**：新 headless 工具 `Samples/bench-tilemap-layers`（1/3/6 层 × 96²/128²/256²），测首铺帧数/总耗时、稳态场景提取、包级耗时（含/不含视口剔除）、可见/总 chunk 比；据此做视口外 chunk 跳过决策（§5）。

## 2. 三层叠放夹具（--smoke-tilemap）

场景 v3，40×24 cell 32（6 chunk）：

| 层 | id | order | collision | 内容 |
|---|---|---|---|---|
| Ground | 1 | −32768 | true | 全图绿地；边框 + 两块内墙（白） |
| Decor | 2 | −100 | false | (3,3)/(4,4) 蓝瓦（tileset 里 solid=true） |
| Top | 3 | 10 | true | (4,4) 橙瓦（压过 Decor） |

- 像素链：(2,2) 绿 → (3,3) 蓝 → (4,4) 橙（三层叠放）；(10,0) 白墙；(5,5) 标记红。
- 合并可走性：Decor 格 solid 但非碰撞 → 可走；Top 格 solid ∧ 碰撞 → 阻挡；墙阻挡 / 空地可走。
- 另播 `NavGoal`（1,10）+ `FlowFollower`（30,10）：Play 首 tick 建场，`nav.walkable` 直接读合并面。
- 帧链（回归仍 `--frames 240`）：f60 Edit 基线 → f70 Play → f78 Play 捕获（**三层 chunk 已铺满** + 变更前）→ f82 改 Decor → f100 非碰撞层零重建 → f102 改 Top → f120 重建完成 → f128 Stop → f145 复原捕获 → f150 裁决。
- 原 ground/wall/marker 三像素断言与 Edit-vs-Play/复原逐位同全部保留。

## 3. 单测

**36,036 → 36,047 checks（+11）**：

- `TestNavLayerCollisionGate`（TilemapTests，9 条）：双层图（Ground 碰撞 / Decor 非碰撞）→ 首建 1 次；Decor 落 solid 瓦 `RecomputeWalkableAt=false`、epoch 不变、合并格仍可走；60 tick 后 `nav.rebuilds` 不变（**改非碰撞层不重建流场**）；Ground 同格落 solid → true / epoch+1 / 合并格 0；下一窗 `nav.rebuilds+1` 且 `nav.walkable` 快照同步转 0。
- `TestVerifyMovementMergedLayers`（GameplayTests，2 条）：同图同瓦，Decor `collision=false` 时穿过 (2,1) 停在碰撞墙 (4,1) 前（x=112）；仅把 `Decor.collision=true` 后停在 (2,1) 前（x=48）——证明合并面只由「碰撞 ∧ 启用 ∧ 已解析」层决定。

## 4. 多层成本测量（bench-tilemap-layers）

headless：空纹理图集 + 全图铺满（最坏成本）+ `RenderableManager` 无剔除。`fill_frames` = 4 chunk/帧预算下铺满帧数；`steady_extract` = `SceneExtractor::Extract`/帧；`steady_packets` = `RenderableManager::Extract` 全量；`view_packets` = 同负载加 1280×720 视口剔除。

| 地图 | 层数 | 总 chunk | fill_frames | fill_ms | alive | steady_extract | steady_packets | view_packets | visible/total chunk |
|---|---|---|---|---|---|---|---|---|---|
| 96² | 1 | 36 | 9 | 0.97 | 9,216 | 0.018ms | 0.19ms | 0.17ms | 12/36 |
| 96² | 3 | 108 | 27 | 2.98 | 27,648 | 0.089ms | 0.83ms | 0.53ms | 36/108 |
| 96² | 6 | 216 | 54 | 17.6 | 55,296 | 0.26ms | 2.44ms | 1.45ms | 72/216 |
| 128² | 1 | 64 | 16 | 1.61 | 16,384 | 0.036ms | 0.35ms | 0.29ms | 12/64 |
| 128² | 3 | 192 | 48 | 7.25 | 49,152 | 0.22ms | 1.93ms | 1.35ms | 36/192 |
| 128² | 6 | 384 | 96 | 24.3 | 98,304 | 0.47ms | 4.79ms | 2.77ms | 72/384 |
| 256² | 3 | 768 | 192 | 86.2 | 196,608 | 0.96ms | 9.87ms | 5.55ms | 36/768 |

读数：

- 稳态 **场景侧** chunk 扫描很便宜：96²×3 0.09ms、128²×3 0.22ms（随层数线性）。
- 包级耗时随**已烘瓦数**走（准备段扫全部槽位）：128²×3 全量 1.93ms，加视口剔除后只降到 1.35ms——剔除省的是可见包输出/排序，不是准备段扫描。要省这一块只能**不烘**视口外 chunk。
- 首铺时间随层数线性放大（4 chunk/帧固定预算）：96²×3 = 27 帧（≈0.45s）、128²×3 = 48 帧（≈0.8s）、256²×3 = 192 帧（≈3.2s）；CPU 总量很小（128²×3 仅 7ms）。

## 5. 视口外 chunk 跳过决策（D-④c）

**本批不做**，依据：

- 目标规模（96² 三层 = 27.6k 瓦）全量准备 0.83ms、可见剔除后 0.53ms；省下的 ~0.3ms 不足以抵消「相机移动 → chunk 创建/销毁」的抖动、边界 popping 与新的失效代数面。
- 128²×3（49k 瓦）全量准备 1.93ms，视口剔除仍 1.35ms；跳过视口外烘培最多省 ~1ms，但要引入按视口补烘/回收的流式生命周期。归为「大图优化」，不在本批 1–1.5 日窗口里做。
- 首铺帧数（4 chunk/帧 × 层数）是更早会撞到的边界：128²×3 0.8s / 256²×3 3.2s。若后续真有大地图，**第一杠杆 = 预算随层数放大（4×层数，上限 16）**，成本 0.3–1ms/帧；比视口流式生命周期简单得多。

**触发条件（登记）**：实际关卡已烘瓦数 > 64k（≈128²×4 层）或 profile 中 tilemap 准备段 > 2ms/帧，再评估视口外 chunk 流式；届时优先做「预算随层数」，仍不够再上视口可见集。本决策记入 [ADR-027 D12 追记](../ADR/ADR-027-Tilemap-Layers.md)。

## 6. 门禁实测

- 单测 **36,047**（floor 35,800）/ ctest **4/4**
- 金回放三档 `mismatches=0`（sim-st / sim-mt / script）
- `--smoke-tilemap` PASS（三层像素 + 合并 + 流场门控 + Edit/Play/复原逐位同）
- `--smoke-tile` PASS（既有作者链不受影响）
- bench-combat-50k：**64fps**（15.52 / 15.59ms，`alive=50002`，`segs=4`；两跑）——本批无引擎热路径改动，与批①/③ 记录同带（15.4ms/65fps）
- 回归 full：三跑均 **46/48**——唯一常驻红 = nsi-template（本机 makensis 3.13 环境坏）；另每跑各撞一个已知抖动位：run1 smoke-tile 注入（隔离 3/3 绿 + `tilemap→ysort→tile` 同序列复跑绿）、run2 smoke-drag 三态（隔离 3 跑 2 绿，M7a §8 登记）、run3 final acceptance fps 门（同跑 bench-survivor 84 绿、final 隔离 2/2 绿）。三处均按 09 §9 归因噪声，非本批代码面。

## 7. 坑

1. **Play 捕获帧必须晚于多层 chunk 铺满**：三层 40×24 = 18 chunk，4/帧 → 5 帧；首版把 Play 捕获从 f100 提前到 f72，第 3 tick 还差 6 个 chunk 未烘，`playSame` 直接红。改 f78 后逐位同。
2. **世界坐标常量与格坐标别混用**：首版 `nav.walkable[(size_t)kTopY * kMapW + 4]` 把「世界 Y=144」当行号（越界 UB），单测/编译都不报，smoke 的 `navFlow=0` 才露头。像素探针用世界坐标、数组索引用独立格常量（`kTopCellX/Y`）。
3. **视口剔除不等于省准备段**：`rm.Extract` 带视口后包数 3024/49152，但耗时只从 1.93 → 1.35ms——准备段仍扫全部槽位。想省必须少烘（§5）。
4. **固定 4 chunk/帧预算会让首铺时间随层数线性增长**：单层时代 6 chunk 图无感；三层 128² 图 48 帧。是否调预算按 §5 触发条件走，不在本批顺手改（会动 `TestTilemapChunkRender` 的预算断言）。

## 8. 复现

```bash
cmake --build --preset mac && ./build/mac/tests/lemon-tests   # 36,047 checks
./build/mac/Editor/lemon-editor --project "$(mktemp -d)" --smoke-tilemap --frames 240 --validate --no-reopen
./build/mac/Editor/lemon-editor --project "$(mktemp -d)" --smoke-tile --frames 140 --validate --no-reopen

B=./build/mac/Samples/bench-tilemap-layers/lemon-bench-tilemap-layers
$B --layers 1 --w 96  --h 96  --frames 300
$B --layers 3 --w 96  --h 96  --frames 300
$B --layers 6 --w 96  --h 96  --frames 300
$B --layers 3 --w 128 --h 128 --frames 300
$B --layers 3 --w 256 --h 256 --frames 300

LEMON_NO_ACTIVATE=1 LEMON_COMBAT_ACTIVE=50000 \
  ./build/mac/Editor/lemon-editor --project demo/combat-test \
  --scene "$PWD/demo/combat-test/Scenes/CombatL.scene" --bench-scene --frames 1800
```
