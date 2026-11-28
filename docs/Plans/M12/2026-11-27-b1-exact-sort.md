# M12 批① —— 精确排序：精灵序列按（sortingLayer, order）严格排

Status: **机器面完成 ✅ 2026-11-28**（开批 2026-11-27，同会话收口）——单测 **35,946** / ctest 4/4 / 金回放三档 `mismatches=0` / 回归 quick **9/9** + full **47/47**；bench-combat-50k 平静态 **61fps**、scene 不劣于同会话基线（交错九对，去两对外部争用后中位 +0.06ms）、`segs=4` 不变；bench-mow 不回退（94.5 对 95.2fps，噪声内）。**D-①a / D-①b 已追认 2026-11-28（[追认](../../DevLog/2026-11-28-m12-b1-b4-ratify.md)，零翻案）；真人观感 = 用户窗口**。事件流水与实测明细 = [DevLog](../../DevLog/2026-11-28-m12-b1-exact-sort.md)。

> 设计基准 = [ADR-026](../../ADR/ADR-026-Sprite-Sort-Exact-Order.md) D1 / D2 / D4 / D5 + S1；枢纽页 = [M12.md](./M12.md) §2 批① / §4 验收映射。
> 开工顺序（用户定）：**先写跨页排序单测（现网为红）→ 再改渲染器**。
> 不在本批：按 Y 排序（批②）、`SpriteRenderer` 字段与 C# / 编辑器面、瓦片多层（批③–⑤）。

## 1. 目标与契约

**契约（D1）**：包序列按 `sortingLayer → order` 非降；两者都相同的包保持稳定——同一批键的包相邻成段，段间按桶序、段内按池序（D4）。`Bake` 不变（连续同键段录制），下游无重排。

**实现形态（D2）**：`orderTier` 退出批键与比较器；分桶搬运后序列做一次全局稳定排序；快路径 = 已按（层, order）非降则不重排。E5 的「桶内 order 全同 + seq 单调 → 跳过桶内排序」由快路径取代（桶内 `stable_sort` 整段退役，不叠加）。

**反例（D7 钉板）**：四个精灵放两张图集页、order 依次 0/1/2/3，现网包序 `p1/o1 p1/o3 p0/o0 p0/o2`。

## 2. 文件级分解（全部落地）

| 文件 | 行（改前） | 改动 |
|---|---|---|
| `tests/engine/RendererTests.cpp` | `TestRenderableExtractOrder` 后新增 | `TestSortExactCrossPage`：跨页交错序 / 创建序无关 / 跨旧档位边界 / 并列成段（单 order 值 · 合并成最短段 · 多 order 值一致性）/ 多层逐层（含 int16 两端） |
| 同上 | 新增 | `TestSortExactTwin`：12 seed 孪生对拍，期望序由测试侧独立复算（层, order, 桶序秩, 池下标）；`TestSortStatsSegments`：`segments` 快路径 = 可见桶数 / 重排后计数 / 视口剔除 / 空场景 |
| 同上 | L196–221 `TestSortStability` | 原用例只对手写向量跑 `std::stable_sort`（不触碰引擎代码，且其模拟的桶内补排本批退役）→ 改写为落真实 Extract 的并列稳定：槽回收使池序 ≠ 创建序，并列按池序；两帧序列逐位同；快路径与计数排序两条路径各一组 |
| 同上 | L164–165 / L181 注释 + `TestBatchKey` | 跨槽比较器口径（层 → 最小 order → 哈希）；增 6 条批键哈希金值（原档 16 内容哈希不变） |
| 同上 | L1080–1088 | `TestTilemapChunkRender` 的 `orderTier` 断言改写为 order（地形 −32768 在前、实体 0 在后） |
| `Engine/Renderer/Renderable.h` | L5–6 / L33–34 / L37–41 / L46–66 / L70–71 | 头注契约；`SpriteBatchKey.orderTier` 位移除并回 `_pad`（8 → 14）；`SameBatch` 去比较；`OrderTierOf` 删除；`MakeBatchKey` 去 tier 参 + 盐位 `kKeyHashSalt`（§4 D-①a）；`sortKey` 注释 |
| 同上 | L164–168 / L178 / L230–240 / 私有成员 | `Stats.segments`；`Entry::seq` 注释（D-①b）；`KeySlot` 删 `lastSeq` / `seqMonotonic`、增 `minOrder`；计数排序暂存（懒分配）+ `StableSortByOrder` |
| `Engine/Renderer/Renderable.cpp` | L214 / L222 / L232–234 / L278 / L289–292 / L311–321 | 键归类与归并去 tier；归并统计改 `orderUniform` + `minOrder` |
| 同上 | L392–405 | 桶序比较器 →（层，桶内最小 order，哈希） |
| 同上 | L450–462 | 桶内 `stable_sort` 删除 → 全局排序段（两级快路径 + 逐层稳定计数排序 + 段数统计） |
| `Engine/Renderer/SceneExtractor.cpp` | L18–19 | `kTerrainOrder` 注释去 tier 口径（数值不变） |
| `Editor/App/EditorAppBench.cpp` | `--bench-scene` RESULT 行 | 追加 `segs=`（`Stats.segments` 的观察口；批② 读数用） |
| `docs/` | — | [DevLog](../../DevLog/2026-11-28-m12-b1-exact-sort.md) · ADR-026 状态 + 实施注记 · 02 §1 排序行 / §3.1 · ADR-021 修订注记落实 · [Manual 04](../../Manual/04-components.md) 排序行 · 08 M12 行 · M12.md / WIP.md / AGENTS.md 指针 |

## 3. 步骤与出口判据

- [x] ⓪ 改前同会话基线：bench-combat-50k（G1）16.94 / 16.88ms · 59fps · scene 7.01；bench-mow 95.1fps
- [x] ① 红测落盘：现网跑红——跨页 `p1/o1 p1/o3 p0/o0 p0/o2`、并列 `t1 t3 t4`（创建序）
- [x] ② 渲染器改动（§2 表）
- [x] ③ 单测全绿 **35,946**（36,085 − 196 旧 `TestSortStability` + 57 新）+ ctest 4/4
- [x] ④ 门禁（D7）：
  - [x] bench-combat-50k：平静态 **61fps**（新 16.36 / 16.37ms 对基线 16.39 / 16.39ms）；scene 九对交错去两对外部争用后中位 +0.06ms（不劣于基线）；`segs=4` 不变
  - [x] 静态 50k 四对：scene 新 6.12–6.61 对基线 6.39–6.94（三对新代码快约 0.25ms，只作不回退读数）
  - [x] bench-mow：三对中位 94.5 对 95.2fps，批数 `4.0 [4..4]` 不变（不回退）
  - [x] 金回放三档 `mismatches=0`
  - [x] 回归 quick **9/9** / full **47/47 rc=0**（smoke 像素断言不变；bench-survivor 83fps）
- [x] ⑤ 文档落账 + 首尾基线对照（收尾两对即尾基线）

## 4. 裁决点（D-①）——已追认 2026-11-28（[追认](../../DevLog/2026-11-28-m12-b1-b4-ratify.md)，零翻案）

- **D-①a 批键哈希混合面保留档位中值盐位（`16<<14`）**。`orderTier` 退出批键后，同序并列跨页的先后 = 批键哈希序。混合面若一并清掉，全部批键哈希都会变，存量场景里「同 order、不同页、相互重叠」的每一对精灵都有五成概率翻面。保留盐位后原档 16 内容（order 0–4095，绝大多数实体）的哈希逐位不变；order < 0 或 ≥ 4096 的内容哈希仍会变（哈希不能依赖 order，否则同页不同 order 的相邻包合不成段）。位值无语义，只为哈希稳定。单测 6 条金值钉住。
- **D-①b `Entry::seq` 保留为创建序戳**，不再参与排序（D4 并列末位 = 池序）。`sortKey` 低 24 位仍可读创建序，供对拍与调诊；不删是为了不动 `sortKey` 布局与 `Create` 热路径。
- **实施与 ADR 字面的出入（已回写 ADR-026 实施注记）**：快路径比 D2 写的更省——先在桶级判「可见桶 order 全同」，命中则连包都不扫；只有桶内 order 不全同时才扫序列。

## 5. 风险与回退

| 风险 | 缓解 / 实况 |
|---|---|
| order < 0 / ≥ 4096 内容的跨页同序并列翻面（D-①a 边界） | 回归 full 47/47 无像素断言变红；真人走查时留意 Ground（−100）类背景与别页同序精灵的叠放 |
| 同页同序并列口径变化（池序取代创建序，D4） | 差异只在槽回收后的同序并列；单测钉「两帧序列逐位同」；截帧对照归批② |
| 5 万门禁回退 | 未触发（61fps、scene 不劣于基线）。回退条款见 [M12.md §3](./M12.md) |
| 计数排序首帧分配 | 暂存懒分配、只增不减；稳态零分配 |

## 6. 复现 / 测量命令

```bash
# 构建 + 单测
cmake --build --preset mac && ./build/mac/tests/lemon-tests
# bench-combat-50k（S5 §4 G1 同款；静态加 LEMON_COMBAT_FREEZE=1）
LEMON_NO_ACTIVATE=1 LEMON_COMBAT_ACTIVE=50000 \
  ./build/mac/Editor/lemon-editor --project demo/combat-test \
  --scene "$PWD/demo/combat-test/Scenes/CombatL.scene" --bench-scene --frames 1800
# bench-mow
./build/mac/Samples/bench-mow/lemon-bench-mow --immediate --frames 900
# 金回放三档 + 回归
tools/ci-daily.sh   # 或 tools/editor-regression.sh quick|full
```
