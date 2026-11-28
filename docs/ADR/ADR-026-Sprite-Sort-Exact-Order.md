# ADR-026：精灵排序改版——按（sortingLayer, order）精确排序 + 可选按 Y 排序

- 日期：2026-11-27（排序 spike 同日出数；**D1–D7 用户 2026-11-27 拍板「都按推荐」**）
- 状态：**已采纳；D1 / D2 / D4 / D5 + S1 已实施**（[M12 批①](../Plans/M12/2026-11-27-b1-exact-sort.md)，机器面 2026-11-28，[DevLog](../DevLog/2026-11-28-m12-b1-exact-sort.md)）；**D3 + S2（按 Y 排序）已实施**（[M12 批②](../Plans/M12/2026-11-28-b2-ysort.md)，机器面 2026-11-28，[DevLog](../DevLog/2026-11-28-m12-b2-ysort.md)）；**D4 补强（跨页并列页稳定序）已实施**（[M12 批⑥](../Plans/M12/2026-11-28-b6-closeout.md)，机器面 2026-11-28，[DevLog](../DevLog/2026-11-28-m12-b6-closeout.md)）。**D-①a/b、D-②a–d 已追认 2026-11-28**（[追认](../DevLog/2026-11-28-m12-b1-b4-ratify.md)，零翻案；随追认订正 D4 范围注与 D-②d 口径表述）；**D-⑥-1/2/3 待追认**。实施注记见文末。spike 结论与数字 = [排序 spike 报告](../Reports/2026-11-27-sort-exact-spike.md)（spike 代码未入库，补丁同目录）。
- 影响：[02-Rendering §1 排序行 / §3.1](../EngineDesign/02-Rendering-Vulkan.md)（现行排序契约，本 ADR 推翻）· [03-ECS](../EngineDesign/03-ECS-Runtime.md)（`SpriteRenderer.flags` bit3）· [05-Editor](../EngineDesign/05-Editor.md)（精灵渲染器「按 Y 排序」勾选行）· [08 路线图 §3](../EngineDesign/08-Development-Roadmap.md)（bench-combat-50k 门禁）· [ADR-021 D1](./ADR-021-Tilemap-Data-Rendering-Navigation.md)（地形 tier 8 垫底条款，由 [ADR-027](./ADR-027-Tilemap-Layers.md) 接续）· M8 批⑤ orderTier（[DevLog 2026-10-11](../DevLog/2026-10-11-m8-b5-night-template-daynight.md)，撤销）
- 前置：[ADR-025 D3](./ADR-025-Entity-Capacity-LOD.md)（E5 提取并行 = 本改动的测量基线）· [战斗场景验证 §4.3 G5](../Plans/M9/2026-11-26-q2-combat-scene-validation.md)（同根因缺口登记）

## 背景

1. **现行契约**（02 §1）：sortingLayer → orderTier（order>>12 分段）→ 批键哈希 → order → 创建序。「桶序即绘制序」，同档位、不同图集页的精灵先后由批键哈希决定，order 不参与。orderTier 是 M8 批⑤ 为「跨页负序背景垫底」打的补丁，不是对比后的选型——合批排序整体移植自 Luma 蓝本。
2. **反例**（单测实测，四个精灵放在两张图集页、order 依次 0/1/2/3）：现网包序 `p1/o1 p1/o3 p0/o0 p0/o2`，order 3 先画、order 0 后画。
3. **后果**：跨页精灵无法按 order 排；瓦片图层要垫在实体下或盖在实体上必须独占实体到不了的档位（多层瓦片因此被迫引入排序带与层数上限）；G5「不同纹理之间不能按 Y 插序，对 ARPG 品类是硬需求」同根因。
4. **spike 结论**（[报告](../Reports/2026-11-27-sort-exact-spike.md)，`adff5a5`，同机同会话对照）：

| 场景 | 现状 | 精确排序，Y 排序关 | 精确排序 + Y 排序（计数排序） |
|---|---|---|---|
| CombatL 5 万怪，每帧 56,628 可见包 | 16.41 / 16.52ms | 16.64ms | 17.31 / 17.49ms |
| Combat 正常 20 波，每帧 5,748 可见包 | 5.45–5.49ms | — | 5.62–5.84ms（绘制段 6 → 740） |

不开 Y 排序没有可测出的代价；开 Y 排序极限场景约 +0.9ms、常规规模约 +0.27ms。朴素全量 `std::sort` 为 +3.3ms，不可取。

## 决策（D1–D7，2026-11-27 拍板）

### D1 排序规则 = sortingLayer → order → 并列稳定

- sortingLayer 小的先画；order 小的先画；两者都相同的包保持稳定——同一批键（图集页、混合、过滤、层）的包相邻成段，段间按桶序、段内按池序。
- 跨图集页严格按 order 排，与 Unity（Sorting Layer + Order in Layer）、Godot（z_index + 树序）的做法一致。
- 备选（不取）：为瓦片图层预留实体到不了的显式带（Lemon 特有机制，无先例）；动态占用带（层数随场景变，且看不到脚本运行时写的 order）。

### D2 实现形态 = 先排序、后合段（orderTier 退出批键）

- `SpriteBatchKey` 去掉 `orderTier`，`OrderTierOf` 删除；桶序比较器改为（层、桶内最小 order、哈希）。
- 包序列在分桶搬运后做一次全局稳定计数排序（按 16 位 order）；多个 sortingLayer 在场时逐层进行。
- 快路径：序列已按（层, order）非降则不重排——order 全同的场景（不开 Y 排序的常态）零成本。E5 的「桶内 order 全同 + seq 单调 → 跳过桶内排序」由它取代。
- `Bake` 不变：仍按连续同键段录制，断批次数由排序结果决定。
- 备选（不取）：保留档位只放宽粒度（仍是 Lemon 特有约定）；全局 `std::sort`（+3.3ms）。

### D3 按 Y 排序 = `SpriteRenderer.flags` bit3，默认不勾

- `kSrYSort = 0x8`。勾选的精灵在提取时 `order = clamp(round(世界 Y), −32768, 32767)`，1 单位 = 1 像素；世界 Y 向下，所以屏幕靠下的后画、画在前面。sortingLayer 照常先比；勾选后手填的 sortOrder 不再生效。
- 默认不勾（Unity / Godot 的默认）。备选（不取）：默认勾选（yami 的做法）——俯视角项目开箱即得，但存量场景的画面顺序会变。
- 存 flags 位而不是新增字段：组件布局与字段数不变（script-tests 布局钉板不动），既有数据的哈希零漂移。原生批量生成的实体（Swarm）同样生效——标志在组件上，与有没有脚本无关。
- 精度边界：order 是 16 位，世界 Y 超出 ±32767px 的部分被夹住（同值并列）。

### D4 并列末位 = 池序，取代「创建序」

- 现网桶内按 sortKey 末 24 位（创建序）稳定排序。新规则下同（sortingLayer, order）的包按「批键桶 → 池下标」稳定排列。
- 帧间稳定：池下标在存活期不变，槽回收只影响新入者。两者只在「槽回收后的同序并列」上有差异。
- **范围注（2026-11-28 批⑥ 落地，按上版预告改写）**：帧间稳定对同页并列无条件成立。跨页并列的先后 = 桶序：可见桶 order 全同（快路径）=（层、桶内最小 order、哈希）；有可见桶 order 不全同 =（层、哈希）——minOrder 退出桶序，同 (layer, order) 的跨页并列按图集页哈希固定序，不随两页当帧最小 order 翻面（[M12 批⑥](../Plans/M12/2026-11-28-b6-closeout.md)；改写前旧注见 [追认 §4](../DevLog/2026-11-28-m12-b1-b4-ratify.md) 与 git 历史）。
- 理由：保留创建序就必须保留桶内排序，spike 实测 5 万可见包 +2.5ms（重复排序档）。
- 防线：并列稳定单测（同序同页两帧序列逐位同）+ 同 Y 密集场截帧对照，确认无闪烁。

### D5 瓦片与精灵同规则

- 地形和瓦片图层的渲染实例带普通 order，不再有 tier 8 垫底特权。现网地形 order = −32768，数值不变，旧档迁移后画面不变。
- 图层 order 的取值与编辑器约定归 [ADR-027 D3](./ADR-027-Tilemap-Layers.md)。

### D6 不变项

- sortingLayer 仍是数值 id（0–255）。本 ADR 不引入命名排序图层；项目需要「背景 / 默认 / 前景」具名层时再议（触发登记）。
- 粒子、光照、文字、UI 不并入本次排序，仍按绘制段固定在精灵之后。Unity / Godot 的粒子参与排序，登记为后续候选。
- 批键上限 64（`kMaxSpriteKeys`）不变。

### D7 验收门禁

| 场景 | 门 |
|---|---|
| bench-combat-50k（CombatL，`--bench-scene`，Y 排序关） | ≥60fps；scene 段不劣于 E5 基线（6.1ms，容噪声） |
| 同场景 + 全体精灵按 Y 排序（诊断夹具） | ≥55fps（spike 57–58）；记录绘制段数 |
| bench-mow 100k sprites + 50k particles | 不回退（E5 实测 108.3fps） |
| 跨页排序单测 | A0 B1 A2 B3 → 包序 o0 o1 o2 o3；同 order 跨页并列按页成段 |
| G5 | combat 夹具：玩家与怪分属不同图集页并勾选 Y 排序，截帧或断言前后关系随 Y 翻转 |
| 金回放三档 | `mismatches=0`（渲染面不入回放；flags 默认值不变） |
| 回归 / 单测 / script-tests | 全绿；既有 orderTier 断言改写为新契约 |

## 形状（冻结；变更走修订注记）

### S1 包序列

- `SpriteBatchKey.orderTier` 位域移除（位宽并回 `_pad`）；`Renderable.h` 头注与 02 §1 排序行同步。
- `RenderableManager::Extract`：桶序比较器 =（layer, minOrder, hash）——**批⑥ 修订**：minOrder 只在可见桶 order 全同（快路径）时参与，否则 =（layer, hash）；全局稳定计数排序；`Stats` 增 `segments`（绘制段数，观察项）。
- `RenderableDesc.order`、`SetSort`、`SetAll` 接口不变。

### S2 SpriteRenderer

- flags：bit0 flipX / bit1 flipY / bit2 enabled / **bit3 ySort**。入档、入哈希随 flags 既有字段。
- C#：`Lemon<SpriteRenderer>.YSort` 属性（读写 flags 位，不进布局表）。
- 编辑器：精灵渲染器字段表内加一行勾选「按 Y 排序」（排在「排序图层」之后；组件专属行，AnimParams 词面具名化先例），勾选后「图层顺序」灰显。

## 后果

- 正向：跨页叠放可预期，与主流引擎心智一致；瓦片图层只是普通 order，多层瓦片不再需要排序带和层数上限；G5 有了根治路径；脚本运行时写 order 不再与图层冲突。
- 代价 / 风险：渲染器热路径改动（排序是全局不变量，出错影响所有画面）；开 Y 排序后断批增加，需把参与 Y 排序的精灵打进同一图集页；并列末位口径变化（D4）；多 sortingLayer 与编辑器双视口的成本 spike 未覆盖。
- 未做：命名排序图层；图层与精灵按 Y 混排（瓦片作为 Y 排序对象）；粒子并入排序；图集打包分组策略；超高地图（高度 ≥ 32767px）的按 Y 排序精度（order 缩放系数）。

## 实施注记（2026-11-28，M12 批①；D-①a / D-①b 已追认 2026-11-28）

批① 落了 D1 / D2 / D4 / D5 与 S1。与上文字面有出入或字面没写到的地方：

- **D-①a 批键哈希保留盐位。** `MakeBatchKey` 的混合面留下 M8 批⑤ 档位中值位（`16<<14`，`kKeyHashSalt`）。`orderTier` 虽然退出批键，但同序并列跨页的先后 = 哈希序：混合面一并清掉的话全部哈希都变，存量场景里同 order、不同页、相互重叠的精灵每一对都有五成概率翻面。留盐位后原档 16 内容（order 0–4095）的哈希逐位不变；order < 0 或 ≥ 4096 的内容哈希仍会变——哈希不能依赖 order，否则同页不同 order 的相邻包合不成一段。单测 6 条金值钉住。
- **D-①b `Entry::seq` 保留为创建序戳**，不再参与排序（D4）。`sortKey` 低 24 位仍可读创建序，供对拍与调诊。
- **快路径比 D2 写的更省。** D2 写「序列已按（层, order）非降则不重排」。实现先在桶级判「可见桶 order 全同」，命中则每桶恰一段、段间按最小 order 递增，连包都不扫；只有桶内 order 不全同时才扫序列，再按层决定是否重排（层内已有序则跳过）。不开 Y 排序的常态零成本由此兑现。
- **`Stats.segments` 语义**：快路径下 = 可见桶数；重排路径在排序后的序列上数（相邻包批键不同 = 换段）。`--bench-scene` RESULT 行带 `segs=`。
- **单测台账 36,085 → 35,946**：旧 `TestSortStability` 的 196 条只对拍 `std::stable_sort`、不触碰引擎代码，且其模拟的桶内补排已退役；新增 57 条全部落真实 `Extract`（跨页 / 并列 / 多层 / 12 seed 孪生对拍 / `segments` / 哈希金值）。
- **D7 实测**：bench-combat-50k 平静态 61fps，scene 不劣于同会话基线（交错九对，去两对外部争用后中位 +0.06ms），`segs=4` 不变；bench-mow 不回退；金回放三档 `mismatches=0`；回归 full 47/47。「同序并列成段」单测 = `A0 B0 A0` 一段、`A0 A1 B1` 两段。明细见 [DevLog](../DevLog/2026-11-28-m12-b1-exact-sort.md)。E5 记录的 6.1ms / 65fps 在这次会话里连改前基线都复现不出（同会话基线 scene 6.6–7.0ms、59–61fps，机器有约 2 核的环境负载），所以「不劣于」按同会话交错对照读，不按 6.1ms 的绝对值。

## 实施注记（2026-11-28，M12 批②；D-②a–d 已追认 2026-11-28）

批② 落了 D3 + S2。字面没写到或落地时定下的细则：

- **换算口径（D-②d）**：`renderer::YSortOrderOf(float)` 是头文件内纯函数（单源可直测）。`round` = 四舍五入远离零（−0.5 → −1）；先钳后转（越界浮点→整型是 UB），两端 `[−32768, 32767]`；NaN 归 0。取 **sim tick 的世界 Y**（`ComputeWorldTransform`，不是渲染插值后的 Y）。层级实体用世界 Y。**订正（2026-11-28 追认时）**：原句「与 Unity / Godot 同口径」无依据（凭机制判断两引擎开插值时按渲染位置排序，未实测），不再作对齐断言；行为不动——实现约束 = order 在提取期随 `SetAll` 推入、早于插值，偏差上界 = 排序相对画面位置最多差 1 tick，仅两精灵在一个 tick 内交叉时先后差 1 帧。
- **旗标面**：`kSrYSort = 0x8`。提取侧 `order = (flags & kSrYSort) ? YSortOrderOf(wt.pos.y) : sr.sortOrder`，`Create` / 每帧 `SetAll` 同用；包级 flip 掩码仍只取 bit0/1，bit3 不漏进包 flags。组件 24B / 6 字段与哈希面不变；不勾时与批① 逐位同。
- **编辑器**：勾选行不是反射字段，画在「排序图层」之后；勾选后「图层顺序」行走 `BeginDisabled`（手填 order 不生效），表下多一行灰字说明（未勾不画——存量场景检查器逐像素同）。属性轨捕获与 `Light2D.flags` 同款（复选框就地写 + Deactivated 提交）；冒烟 `--smoke-ysort` 有真实点击 + Undo 复原断言。
- **C#**：`SpriteRenderer.YSort` 属性读写 flags bit3，不进布局表；struct 属性取到副本后须 `SetComponent` 写回。
- **G5 载体（D-②a）**：新冒烟 `--smoke-ysort`（回归 full +1 步）。夹具 = 空目录自播种的合成项目（`player.png` 红 32×48 / `mob.png` 蓝 32×32，分属两图集页），不拷 combat-test 真素材。断言：默认不勾时手填 order 决定前后；勾选后 Edit / Play 两态跨页前后随 Y 翻转；翻回与首帧逐位同；检查器勾选行注入（bit3 置位 + 灰显路径）+ Undo 复原逐位同；240 只同 Y 重叠密集场首帧 / 往返 / Play / Undo 帧逐位同（D4 并列防线）。`LEMON_SMOKE_YSORT_SHOT_DIR=<dir>` 可落七张 PNG 供真人观感。
- **诊断夹具（D-②b）**：combat-test 环境开关 `LEMON_COMBAT_YSORT=1` 给刷出的全体精灵（含玩家）叠 bit3，ready 行带 `ysort=`。默认关，既有档零变化。实测 CombatL 5 万怪：Y 关 15.0ms / 66–67fps / `segs=4`；Y 开 15.8–16.5ms / 61–63fps / `segs=5`——D7 门 ≥55fps 通过；scene 段 +0.8–1.1ms，与 spike 的 +0.9ms 一致。
- **D4 并列边界**：同 Y（同 order）并列的包按桶序成段（页内最小 Y 小的在前）；页最小 Y 互穿时并列先后可能翻面，只在精确同像素行且重叠时可见。密集场两帧逐位同、存活期池序不变。补强（可见桶 order 不全同时桶序只按哈希）已于批⑥ 落地（见文末批⑥ 注记与 D4 范围注改写）；排入记录见 [追认 §4](../DevLog/2026-11-28-m12-b1-b4-ratify.md)。
- **精度边界**：order 16 位，世界 Y 超出 ±32767px 夹在两端（同值并列）；超高地图的缩放系数仍为「未做」。

## 实施注记（2026-11-28，M12 批⑥；D-⑥-1/2/3 待随真人走查追认）

- **D4 补强落地（D-⑥-1，跨页并列页稳定序）**：`Extract` per-viewport 段改为「归并各桶可见合计 → 判定 → 排桶序 → 改写游标」——可见桶 order 全同（快路径）桶序 =（layer, minOrder, hash）不变；有可见桶 order 不全同 =（layer, hash），minOrder 不参与。按 Y 排序时每页最小 order 就是该页当帧最小 Y、逐帧变化，旧桶序使同 (layer, order) 的跨页并列随两页最小 Y 互穿整体翻面；落地后并列先后在页生命周期内恒定。判定用本视口可见合计（某桶 order 不全同但本视口不可见 = 不触发）；加法量级不变（一次 chunk×slot 归并），快路径免扫包与 `Stats.segments` 口径不变。提交 `bc84ef2`。
- **单测**：④b 与 12-seed 孪生对拍的桶序秩复算随规则更新（两页哈希现算比较，不写死页号；偶数 seed 快路径仍带 minOrder）；新增 `TestSortTiePageStable`（p0={10,20} / p1={5,20}，`SetSort` 把 p0 的 10 改 1 使两页最小 order 领先互换——SetSort 不失效准备缓存，改序后须 `BeginSimTick` 再 Extract——order 20 并列先后不变）。引擎未改时新用例红（`FAIL: exact-sort: order-0 first, order-1 tie follows batch-key hash order`），改后绿；单测 36,095 → **36,101**（+6：新用例 4 + 计数口径 2）。
- **图层页信息行（D-⑥-2，设计稿 3.3）**：`layers::CountYSorted` 纯函数（`kSrEnabled ∧ kSrYSort` 同勾才计，视图与 `SceneExtractor::Extract` 精灵段一致）；检查器图层页信息行后补一行「{0} 个精灵按 Y 排序（order = 世界 Y）」（en：`{0} sprites sort by Y (order = world Y)`），计数 0 不画。防线 = 纯函数单测 + check_alignment **687/687**，`--smoke-tile` 不扩（D-⑥-3）。提交 `83e8f4d`。
- **机器面**：`--smoke-ysort` / `--smoke-tile` PASS；gate l1 **23/23**（首跑 1 步噪声红、隔离复跑全绿；金回放按映射表不带——渲染面不入回放）；gate l2 回归 full **48/48**（历史 nsi-template 本机 makensis 红当日未复现）+ 金回放三档 `mismatches=0` + script-tests 2,157 持平；性能终测 bench-combat-50k Y 关 **85fps**·`segs=4`、`LEMON_COMBAT_YSORT=1` **82fps**·`segs=5`（门 ≥55）、bench-mow **95.8fps PASS**。明细见 [DevLog](../DevLog/2026-11-28-m12-b6-closeout.md)；真人走查 = [清单](../Plans/M12/2026-11-28-walkthrough-m12-b6.md)。

## 参考

- spike：[2026-11-27-sort-exact-spike.md](../Reports/2026-11-27-sort-exact-spike.md)（含补丁与复现命令）
- 设计稿：[docs/TilemapLayers/](../TilemapLayers/build-prototypes.mjs)（`prototype-*.svg`，按 Y 排序勾选见总览页 §4）
- 现行实现：`Engine/Renderer/Renderable.cpp`（Extract 桶序与桶内排序）、`Engine/Renderer/SceneExtractor.cpp`（实体 order 推送）、`tests/engine/RendererTests.cpp`（batchkey 布局、chunk 垫底断言）
- 由来：[M8 批⑤ DevLog](../DevLog/2026-10-11-m8-b5-night-template-daynight.md)（orderTier）、[02 §1](../EngineDesign/02-Rendering-Vulkan.md)
