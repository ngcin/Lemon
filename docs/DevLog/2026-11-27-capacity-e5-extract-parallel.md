# 2026-11-27 — 50k 容量 E5：渲染提取并行 + 提炼视图剔除

Status: **机器面 done（2026-11-27）→ S5 已收批**——50k 活跃收敛 **19.21 → 15.34–15.43ms / 52 → 65fps**
（1800 帧）；`scene` 9.7 → **6.12–6.15ms**（600 帧 5.4ms；目标 <6 长跑贴边）；静态 50k
**11.18ms / 89fps**（不回退且优于 S3 的 16.7ms/60）。正常 20 波 smoke 计数与 E4b 一致；
engine-tests **36,085** / script-tests 2,151 / 金回放三档 PASS / quick 回归 9/9。设计：
[ADR-025](../ADR/ADR-025-Entity-Capacity-LOD.md)（D3/D7）·
[S5 批文件](../Plans/M9/2026-11-27-s5-capacity-e4e5-design.md)。

## 1. 实现（ADR-025 D3）

### 1.1 准备段并行（`RenderableManager::Extract`）

| 步 | 内容 |
|---|---|
| 切分 | 固定 256 实体一 chunk；每 chunk 独立键表（≤64 键），实体写自己的 `prepared_[i]`（无效 = `slot 0xFF` 哨兵） |
| 归并 | 按 chunk 序串行合并局部键 → 全局 `slots_`：槽号/包序与串行单遍逐位相同（chunk 序 = 实体序） |
| 剔除/计数 | 并行：每 chunk 私有 `slots × count` 行 + 逐实体可见位 |
| 分桶 | 串行前缀（可见计数 → 桶起点 + 每 chunk 桶内游标）→ 并行 scatter（chunk 行互斥，桶内实体序固定） |
| 排序 | 每桶：`order` 全同且 sortKey 的 `seq` 随准备序单调 → 稳定排序为恒等，整桶跳过（50k 平铺怪海 order=10 全同，省一次 stable_sort） |
| 线程 | `JobSystem*` 由调用方传入（编辑器 `ctx.ActiveWorld().Jobs()` / lemon-game `world.Jobs()`）；`nullptr` = **单 chunk 串行**（局部键表 64 键 = 全局上限，首见序同，不为 samples/单测加逐 chunk 归并开销） |

### 1.2 提炼视图剔除（`SetExtractView`）

- 编辑器传入**双视口并集 + 256px margin**；lemon-game 传游戏视口 + 256。
- 准备段对不在此视图内的实体直接 `slot 0xFF`（不进键表/包）；Renderable 状态仍由
  `SceneExtractor` 每 tick 更新 → 再入视口时 prev/cur 插值基线不破，无拉丝。
- per-viewport 剔除仍按各自视口精确执行（提炼视图只做保守粗剔）。
- `LastStats().culled` 语义微调：提炼期剔掉的条目不进入 per-viewport culled 计数
  （可见数/包内容不变；无测试依赖该计数等于全量口径）。

### 1.3 测量口径稳定（编辑器 `--bench-scene`）

- 关闭 Profiler/Console 诊断面板：系统分解由 RESULT 行输出；底部 dock 标签选中态
  （诊断重面板 vs Assets）会让 `ui` 段在 1↔3ms 漂移。
- 跳过 SceneView 的 hover 拾取：`Pick` 是 O(实体数) 编辑器交互成本（50k 场实测
  ~2ms，且随鼠标位置漂移），与引擎容量门禁无关。
- `LEMON_EXTRACT_SERIAL=1` 保留为 A/B 诊断口（强制 jobs=nullptr）。
- 结果：`ui` 稳定 ~1.1ms；门禁数字只反映引擎/渲染侧。

## 2. 实测（50k 活跃收敛，CombatL，1800 帧）

| 指标 | E4b | E5 |
|---|---|---|
| avg / fps | 19.21ms / 52fps | **15.34–15.43ms / 65fps** |
| sim | 6.98 | 6.42–6.52 |
| Separation | 2.895 | 2.74 |
| SpatialHashRebuild | 1.556 | 1.51 |
| Animator | 1.030 | 1.03 |
| Swarm | 0.690 | 0.60 |
| scene | 9.73 | **6.12–6.15**（1800；600 帧 5.36） |
| ui | 1.14 | 1.06（关闭诊断面板后） |
| frameMax | 55.9 | 39.1 |

- 静态 50k（`LEMON_COMBAT_FREEZE=1`）：**11.18ms / 89fps**，scene 5.45（S3 静态
  16.73ms/60 → 无回退且更快）。
- 600 帧短跑：14.65ms / 68fps（scene 5.36，尖刺 0）。
- 尖刺帧 >25ms：1800 帧 1–5 个（E4b 为 10），max 39ms。

## 3. 正确性/门禁

- engine-tests **36,085** checks OK（+8：并行准备 vs 串行逐位同（多图集/层/order/
  翻面/视口剔除）+ 第二视口缓存 + 提炼视图剔除包等价）。
- script-tests **2,151** checks OK（布局 38 comps / 166 fields 不变）。
- 正常 20 波 `ai=swarm` smoke：`kills=9991 nativeKills=9991 hits=20282
  swordHits=18536 swords=1320 orbCasts=1 orbHits=1746 flashes=2847 => OK` +
  `editor-smoke PASS`（与 E4b 逐项一致）。
- 金回放三档 **PASS**：`m7b-p1-sim-st` / `m7b-p1-sim-mt` / `m8b1-script` 全
  `mismatches=0`（渲染面不入回放；引擎侧无改动）。
- `tools/editor-regression.sh quick build/mac`：**PASS=9 FAIL=0**（ctest 4/4 /
  guid-lint / basic / smoke-close×2 / smoke-drag / smoke-ui / smoke-assets / hidpi）。
- 渲染面专项：`--smoke-light` **PASS**（base/on/off/mask/blob/plan/tier/gizmo）、
  `--smoke-fx` **PASS**（base/chainOn/bloom/chainPass/wave/waveGone/offIdentical）。
- A/B 诊断口：`LEMON_EXTRACT_SERIAL=1` 600 帧 = 16.87ms/59fps（并行 14.7–15.4ms/65+）。
- 串行档不回退：bench-mow 100k sprites + 50k particles **fps=108.3**（08 §3 基线
  107fps）——`jobs=nullptr` 单 chunk 路径未给 samples 加归并开销。
- 08 §3 性能场景已登记 `bench-combat-50k`（活跃 15.4ms/65fps、静态 11.2ms/89fps）。
- 50k 游戏视口截图：怪海铺满视口、堆叠与 E4b 基线一致（
  `docs/Baselines/2026-11-27-capacity-e5-50k-game.jpg` = lemon-game 2560×1440 实帧；
  E4b 编辑器基线 `docs/Baselines/2026-11-27-capacity-e4b-50k.jpg`）。
- vtable **61** 不变；组件 37 / 系统 22 不变。

## 4. 已知边界/后续

- **S5 收批（2026-11-27）**：full 回归 44/47——ctest 与 smoke-assets 两项负载抖动
  隔离复跑绿，nsi-template = `makensis` 3.13 环境坏（最小脚本 `std::bad_alloc`，
  `brew reinstall makensis` 后复跑）；见 [收批 DevLog](2026-11-27-s5-closeout.md)。
- `prepared_`/`packets_` 按 Renderable 池高水位分配（CombatL = 50k 怪 + 65k 瓦 ≈
  115k 条 × ~64B × 2 ≈ 15MB）。高 churn 大池场景的内存可后续改紧凑活表；
  当前 50k 容量目标下可接受。
- 提炼视图粗剔依赖调用方传入覆盖全部视口的并集；未设置 = 全量准备（默认安全）。
- 真人观感复核（50k 怪海/正常 20 波）= 用户窗口。
