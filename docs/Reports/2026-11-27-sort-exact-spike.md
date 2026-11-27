# 2026-11-27 — 排序改版 spike：精灵序列按（sortingLayer, order）精确排序

Status: **一次性快照 · spike 代码未入库**。结论 = **可行**：不开 Y 排序时没有可测出的代价；开 Y 排序在 5 万可见包的极限场景 **+0.9ms**、常规 20 波 **+0.27ms**。工作树已还原到 `adff5a5` 并重编译（engine-tests 36,085 通过），补丁见同目录 [`2026-11-27-sort-exact-spike.patch`](./2026-11-27-sort-exact-spike.patch)。

关联：[02-Rendering §1 排序行](../EngineDesign/02-Rendering-Vulkan.md)（现行契约）· [ADR-025](../ADR/ADR-025-Entity-Capacity-LOD.md)（E5 提取并行）· [S5 批文件 §4](../Plans/M9/2026-11-27-s5-capacity-e4e5-design.md)（测量命令）· [战斗场景验证 §4.3 G5](../Plans/M9/2026-11-26-q2-combat-scene-validation.md)（已登记缺口）· [M8 批⑤ DevLog](../DevLog/2026-10-11-m8-b5-night-template-daynight.md)（orderTier 由来）。

## 1. 问题

现网规则（02 §1）：sortingLayer → orderTier（order>>12 分段）→ 批键哈希 → order → 创建序。「桶序即绘制序」，同档位、不同图集页的精灵先后由批哈希决定，order 不参与。

单测反例（四个精灵放在两张图集页，order 依次 0、1、2、3）：现网包序是 `p1/o1 p1/o3 p0/o0 p0/o2`。order 3（应盖在最上）先画，order 0（应垫底）后画。

后果：

- 跨图集页的精灵无法按 order 排。
- 瓦片图层要垫在实体下或盖在实体上，必须独占实体到不了的档位，多层瓦片设计因此被迫引入排序带和层数上限。
- G5「不同纹理之间不能按 Y 插序，对 ARPG 品类是硬需求」是同一个根因。

## 2. 目标规则

1. sortingLayer 小的先画。
2. order 小的先画。
3. 两者都相同，保持稳定：同图集页的包成段，段内按创建序。
4. 精灵勾「按 Y 排序」后，引擎每帧把 order 设为世界 Y（世界 Y 向下，靠下的后画，画在前面）。

实现形态是先排好序，再把相邻同批键的包合成一段（Unity、Godot 的做法），取代现网的「先分桶、桶序即绘制序」。

## 3. spike 做法

全部由环境变量门控，默认路径逐位不变：

| 开关 | 作用 |
|---|---|
| `LEMON_SORT_EXACT=1` | 全局 `std::sort`，键为（层, order, 64 位桶哈希, 创建序）。朴素实现，成本上界 |
| `LEMON_SORT_EXACT=2` | 桶内排序照旧，再加一次全局稳定计数排序（按 16 位 order）。重复排序，只作对照 |
| `LEMON_SORT_EXACT=3` | 跳过桶内排序，只做一次全局稳定计数排序。精简实现 |
| `LEMON_SORT_YSORT=1` | `SceneExtractor` 把实体的 order 换成世界 Y。全体精灵都参与，是粗版 |
| `LEMON_SORT_STATS=1` | 统计绘制段数、order 值域、快路径是否命中 |

三档 `EXACT` 的共同点：批键里的 orderTier 钉成 16（不再有档位）；桶按（层、桶内最小 order、哈希）排。桶内 order 全同时（不开 Y 排序的常态），包序列天然按（层, order）非降，快路径命中，不重排。

改动面：`Renderable.cpp/.h`、`SceneExtractor.cpp`、`EditorAppBench.cpp`（RESULT 行加字段）、`RendererTests.cpp`（一次性验证用例）。

## 4. 测量口径

命令与 S5 §4 的 G1 逐字相同：编辑器 `--bench-scene`，`CombatL.scene`，`LEMON_COMBAT_ACTIVE=50000`，1800 帧，`LEMON_NO_ACTIVATE=1`。常规规模用 `Combat.scene` 正常 20 波，900 帧。机器与 S3、S5 相同（S3 记载为 macOS / MoltenVK / AMD RX 590）。

本次基线（16.4–16.6ms）慢于 E5 当时记录的 15.4ms，sim 段也高了约 0.5ms，所以只在同会话内对照，不与 E5 数字比较。基线首尾共四次：16.41 / 16.52 / 16.53 / 16.59ms，噪声约 ±0.1ms。

## 5. 结果

### 5.1 极限场景（CombatL，每帧 56,628 个可见包）

| 配置 | 帧时间 | scene 段 | fps | 尖刺帧 >25ms | 绘制段数 |
|---|---|---|---|---|---|
| 现状（首尾各一次） | 16.41 / 16.52ms | 6.99 / 7.08 | 61 | 11 / 12 | 4 |
| 精确排序，Y 排序关（快路径命中） | 16.64ms | 7.15 | 60 | 14 | 4 |
| 精确排序 + Y 排序，计数排序（两次） | 17.31 / 17.49ms | 7.79 / 7.87 | 58 / 57 | 12 / 11 | 5 |
| 精确排序 + Y 排序，朴素全量排序 | 19.86ms | 10.16 | 50 | 20 | 5 |

### 5.2 常规规模（Combat 正常 20 波，每帧 5,748 个可见包）

| 配置 | 帧时间 | scene 段 | fps | 绘制段数 |
|---|---|---|---|---|
| 现状（交错 3 次） | 5.45 / 5.46 / 5.49ms | 1.21 / 1.16 / 1.17 | 184 / 183 / 182 | 6 |
| 精确排序 + Y 排序（交错 3 次） | 5.77 / 5.84 / 5.62ms | 1.17 / 1.19 / 1.16 | 173 / 171 / 178 | 740 |
| 精确排序，Y 排序关（单次） | 5.10ms | 0.85 | 196 | 6 |

最后一行只跑了一次，且低于现状，没有复核，不作为结论依据。极限场景已覆盖「Y 排序关时零代价」这一条。

### 5.3 正确性（一次性单测，进程级开关）

`p` 为图集页，`o` 为 order。第一组四个精灵按 A0、B1、A2、B3 放在两页上；第二组三个精灵同 order 跨页；第三组三个实体 Y 为 100、−50、300。

| 进程开关 | 跨页交错 | 同 order 并列 | Y 排序 |
|---|---|---|---|
| 无（现网） | `p1/o1 p1/o3 p0/o0 p0/o2` | `p1/o0 p0/o0 p0/o0` | — |
| `EXACT=1` 或 `EXACT=3` | `p0/o0 p1/o1 p0/o2 p1/o3` | `p1/o0 p0/o0 p0/o0` | — |
| `EXACT=1` 或 `EXACT=3` 加 `YSORT=1` | 同上 | 同上 | `o-50 o100 o300` |

截图验证没有采用：编辑器选择框和移动箭头盖在精灵上，怪又是密集的小三角，肉眼判断不可靠。

## 6. 第一轮数字作废的原因

spike 自身有两处问题，修正后重测：

- Y 排序档叠在旧流程上，旧的桶内排序每帧仍在跑，等于排了两次。E5 之所以扛得住 5 万实体，靠的正是「order 全同就跳过桶内排序」，Y 排序一开这个捷径失效。`EXACT=2` 测得的 +3.5ms（20.14ms）就是这个重复排序的数字。
- 朴素档用 sortKey 里的 16 位桶摘要当桶身份，而它对只差图集页的批并不唯一，并列的包被交错开，绘制段数从 4 涨到 220。改成 64 位桶哈希后恢复到 5 段。

## 7. 解读与边界

- **不开 Y 排序：零代价。** 差值 0.1–0.2ms，在噪声内，绘制段数不变。
- **开 Y 排序有两项独立成本。** 一是排序本身：极限场景约 +0.9ms（计数排序）。二是断批：常规战斗里怪、玩家、飞剑、特效在不同图集页，按 Y 排序后交错出现，段数从 6 涨到 740，整帧约 +0.27ms，scene 段不变。Unity、Godot 同样如此，解法是把参与 Y 排序的精灵打进同一图集页。
- **spike 的 Y 排序是粗版。** 所有精灵都参与，包括血条和特效。做成按精灵勾选后，参与的更少，断批也更少。
- **朴素全量排序不可取。** 极限场景 +3.3ms。
- **并列顺序有差异。** 精简档里同 order 的包按池下标排，现网按创建序。两者都稳定，但正式实现要定一个，并检查同 Y 挤在一起时会不会闪。
- **没覆盖**：多个 sortingLayer 同时在场（spike 回退到 `std::sort`，未优化）、编辑器双视口、多图集页交错的最坏情况、长时间运行、尖刺帧归因。
- 64 键上限（`kMaxSpriteKeys`）不变。

## 8. 正式实现的要点（供批次计划）

1. `orderTier` 退出批键和比较器；02 §1 排序行、`Renderable.h` 头注、M8 批⑤ 相关注释同步修订，走 ADR。
2. 桶内排序与全局排序合并成一次：散列后做一遍稳定计数排序（按 order），保留「序列已有序则跳过」的快路径。
3. 桶序改按（层、桶内最小 order、哈希），保证 order 全同的场景命中快路径。
4. `SpriteRenderer` 增加「按 Y 排序」字段；`SceneExtractor` 在 `SetAll` 处换算成 order。
5. 瓦片图层只带 `order` 一个排序值；分隔线上下两段由编辑器用普通 order 值表达，不再需要排序带。
6. 既有测试里断言 `orderTier` 的用例（`RendererTests.cpp` 的 batchkey 布局、chunk 垫底两条）需改写为新契约。

## 9. 复现

```bash
git apply docs/Reports/2026-11-27-sort-exact-spike.patch   # 基于 adff5a5
cmake --build --preset mac
# 极限场景（S5 §4 G1 同款）
LEMON_NO_ACTIVATE=1 LEMON_COMBAT_ACTIVE=50000 LEMON_SORT_EXACT=3 LEMON_SORT_YSORT=1 \
  ./build/mac/Editor/lemon-editor --project demo/combat-test \
  --scene "$PWD/demo/combat-test/Scenes/CombatL.scene" --bench-scene --frames 1800
# 一次性单测（三个开关组合见 §5.3）
LEMON_SORT_SPIKE_TEST=1 LEMON_SORT_EXACT=3 LEMON_SORT_YSORT=1 ./build/mac/tests/lemon-tests
# 测完还原
git checkout -- Engine/Renderer/Renderable.cpp Engine/Renderer/Renderable.h \
  Engine/Renderer/SceneExtractor.cpp Editor/App/EditorAppBench.cpp tests/engine/RendererTests.cpp
cmake --build --preset mac
```

## 附录 A · 原始结果行

`frameAvg` 为整帧均值，`scene` / `sim` 为分段均值，`segs` 为绘制段数，`fast=1` 表示快路径命中（未重排），`vis` 为可见包数。

极限场景（第二轮，修正后）：

```
off        frameAvg=16.41ms fps=61 scene=6.99 sim=6.68 >25ms: 11 | vis=56628
exact1     frameAvg=16.64ms fps=60 scene=7.15 sim=6.71 >25ms: 14 | vis=56628 segs=4 fast=1 | LEMON_SORT_EXACT=1
y3         frameAvg=17.31ms fps=58 scene=7.79 sim=6.77 >25ms: 12 | vis=56628 segs=5 fast=0 | LEMON_SORT_EXACT=3 LEMON_SORT_YSORT=1
y1         frameAvg=19.86ms fps=50 scene=10.16 sim=6.83 >25ms: 20 | vis=56628 segs=5 fast=0 | LEMON_SORT_EXACT=1 LEMON_SORT_YSORT=1
y3b        frameAvg=17.49ms fps=57 scene=7.87 sim=6.85 >25ms: 11 | vis=56628 segs=5 fast=0 | LEMON_SORT_EXACT=3 LEMON_SORT_YSORT=1
off2       frameAvg=16.52ms fps=61 scene=7.08 sim=6.70 >25ms: 12 | vis=56628
```

常规规模（交错 3 次）：

```
n_exact    frameAvg=5.10ms fps=196 scene=0.85 sim=2.65 >25ms: 1 | vis=5748 segs=6 fast=1 | LEMON_SORT_EXACT=3
n_off1     frameAvg=5.45ms fps=184 scene=1.21 sim=2.67 >25ms: 0 | vis=5748
n_y3_1     frameAvg=5.77ms fps=173 scene=1.17 sim=2.82 >25ms: 1 | vis=5748 segs=740 fast=0 | LEMON_SORT_EXACT=3 LEMON_SORT_YSORT=1
n_off2     frameAvg=5.46ms fps=183 scene=1.16 sim=2.70 >25ms: 2 | vis=5748
n_y3_2     frameAvg=5.84ms fps=171 scene=1.19 sim=2.87 >25ms: 1 | vis=5748 segs=740 fast=0 | LEMON_SORT_EXACT=3 LEMON_SORT_YSORT=1
n_off3     frameAvg=5.49ms fps=182 scene=1.17 sim=2.71 >25ms: 1 | vis=5748
n_y3_3     frameAvg=5.62ms fps=178 scene=1.16 sim=2.69 >25ms: 1 | vis=5748 segs=740 fast=0 | LEMON_SORT_EXACT=3 LEMON_SORT_YSORT=1
```
