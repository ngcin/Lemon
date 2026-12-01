# M15 批⑯ —— 「添加组件」弹层分组折叠（组件分类）

Status: **✅ 机器面 2026-12-01**（T1–T4 全落：内核 `ComponentCategory` + 弹层分组折叠树 + zh/en 文案 + 原型同步；单测 **36,765（+88）** · 绊线 36,300 · l0 **10/10** · l1 20/23（3 步环境红，隔离复跑绿）+ 金回放 3/3 · **l2 `ci-daily` rc=0（回归 full 51/51 + bench + 金回放三档）** · 原型 `--audit --strict` rc=0；视觉验收并入[统一走查清单 §H](./2026-11-30-walkthrough-m15.md)；**未提交**）

## 1. 目标与范围

用户 2026-12-01：「编辑器的添加组件列表太多了，可以考虑一下分类」。一轮 check-in 三项拍板（均按推荐）：**呈现 = 分组折叠树**（默认收起 + 计数，点击就地展开，搜索态跨分类平铺）/ **分类存放 = 注册表加 `category` 字段**（登记处即分类处，不另设编辑器侧映射表）/ **推进 = 直接实现**（本批）。

- **内核**：`ComponentMeta` 尾部追加 `category`（`ComponentCategory` 枚举，默认 `Other`）；7 个 `REGISTER*` 宏加 `cat` 参数，38 处登记逐项归类。
- **编辑器**：`InspectorPanel`「添加组件」弹层由平铺 `MenuItem` 改为按分类的 `TreeNode` 折叠组（组名 + 右端可添加计数；每次打开重置为收起；空组隐藏；搜索非空时平铺，语义同前）。
- **文案**：`insp.cat.*` 9 键（zh/en）；`text-parity-inspector.md` 归入「保留」。
- **原型**：`panels.mjs` 弹层改分组并重生成 `prototype-inspector.svg`。
- **测试**：`TestComponentCategories`（期望表逐项核对 + 默认 `Other` + 具名分类非空 + `Other` 恒空 + 登记序抽查）。

**不做**：C# 脚本组件分类（走独立「添加脚本」菜单，不在本列表）；分类名参与搜索匹配；记忆展开态；组内排序（仍按登记序）；组内图标；分类改名 / 自定义。

## 2. T0 预检（2026-12-01 实读）

| # | 事实 | 证据 |
|---|---|---|
| 1 | 弹层按 `reg.Count()` 登记序平铺 `MenuItem`，已有搜索框（ASCII 不区分大小写匹配显示名），无任何分组 | `Editor/Panels/InspectorPanel.cpp:1861-1893`（改前） |
| 2 | `ProtectedComponent` = Transform2D / Meta / DestroyQueueTag → 实际可添加 **35** 项（38 − 3） | `InspectorPanel.cpp:56` |
| 3 | `ComponentMeta` 无分类字段；注册序 = id 契约（注释反复「表尾追加」）→ 分类只能是旁挂字段，不能靠重排登记 | `Engine/ECS/ComponentRegistry.h:95`、`Engine/Components/ComponentCatalog.cpp:534-580` |
| 4 | C# 脚本组件不在本列表（独立「添加脚本」菜单） | `InspectorPanel.cpp:1902` 注释 |
| 5 | ImGui 1.92.9b：弹层内只有 `Selectable` / `MenuItem` 点击会关闭父弹层，`TreeNode` 不会；`SetNextItemOpen(…, Always)` 先于点击切换生效（`TreeNodeUpdateNextOpen` → `toggled` 翻转 → 返回） | `build/mac/_deps/imgui-src/imgui_widgets.cpp`：`SelectableEx` 7582 / `TreeNodeBehavior` |
| 6 | 回归链零驱动 `add_comp` 弹层（无步引用）→ 改动不牵动既有回归锚 | grep `add_comp|添加组件` 于 `tools/` + `tests/`：仅 EcsTests 一条注释 |
| 7 | 原型 `panels.mjs` 把弹层画成平铺列表（320×360） | `docs/EditorUI/panels.mjs:445-468`（改前） |
| 8 | `text-parity.check.mjs` **在本批之前已红**（批⑭⑮欠账：chrome `menu.*` / `pref.*` 26 键未归类、6 个已删 menu 键仍在表、hierarchy `hier.create*` / `hier.ctx_create_*` 6 键悬空）；该校验不在 l0/l1/l2 门禁内 | 校验输出：本批 51 → 归类后 41（inspector 模块 0） |

## 3. 分类归属（38 项）

| 分类（= 枚举序 = 弹层分组序） | zh / en | 组件 | 数 |
|---|---|---|---|
| `Core` | 核心 / Core | Transform2D · Meta · DestroyQueueTag（受保护不列）· Hierarchy · Velocity | 5（列 2） |
| `Rendering` | 渲染 / Rendering | SpriteRenderer · ParticleEmitterRef · SortingOverride · Light2D · BlobShadow2D | 5 |
| `Animation` | 动画 / Animation | Animator2D · AnimGraph · AnimParams | 3 |
| `AiMovement` | AI 与移动 / AI & Movement | Mover · Patrol · Chase · Flee · FlowFollower · SwarmAgent · NavGoal · NavBlocker | 8 |
| `Combat` | 战斗 / Combat | Health · Shooter · Projectile · Hazard · Trigger2D · Knockback · Stats | 7 |
| `Progression` | 成长与物品 / Progression | Collectible · StatusEffects · Inventory · Equipment · XpProgress · IncrementalState | 6 |
| `LevelFlow` | 关卡与流程 / Level & Flow | Spawner · WaveDirector | 2 |
| `UiAudio` | UI 与音频 / UI & Audio | UIDocument · AudioSource | 2 |
| `Other` | 其他 / Other | —（内置目录恒空；弹层隐藏空组） | 0 |

与 [03 文档 §3](../../EngineDesign/03-ECS-Runtime.md) 四组（Core / Render / Behavior / Gameplay）的关系 = **显示层细分**：Behavior 按用途拆入 AI 与移动 / 战斗 / 关卡与流程（Collectible 归成长）；Gameplay 拆入战斗（Stats）/ 成长与物品；Animator2D 从 Render 拆出独立成动画组；M6b/M6c/M8/M9 后增组件按性质入组。

与 check-in 预览（当时标注「暂定归属，可改」）的两处差异，实现时按字段语义修正并已报用户：① 「其他 1（Velocity）」→「核心 2」：Hierarchy 未受保护、属通用结构，与 Velocity 同归核心，「其他」只留作兜底；② IncrementalState（`rate / multiplier / cached`）由「关卡与流程」改归「成长与物品」。

## 4. 设计决定

- **D-A 分类放注册表，不做编辑器侧映射表**：单一事实源；`editorMeta` 已是「编辑器元数据进内核注册表」的先例；`REGISTER*` 登记处即分类处 → 新增组件漏归类时单测期望表行数对不上即红（防线前移到登记点，而非靠人记映射表）。代价 = 改 `Engine/ECS` 头（尾部默认成员，既有聚合初始化不破；纯枚举 + POD 字段，无新增虚函数）。
- **D-B 分类不进任何契约**：不进序列化、不进状态哈希流、与登记序 id 无关——l1 带金回放三档即为此验证。
- **D-C 展开态显式镜像 + 每次打开重置**：`static bool addCompCatOpen[Count]` 经 `SetNextItemOpen(…, Always)` 驱动 TreeNode、以返回值回写；打开弹层时清零 = 恒为收起态（用户诉求是「太长」，不是「记住展开」）。不直接读写弹层窗口的 `StateStorage`，避免与其生命周期耦合。
- **D-D 组头用 `TreeNode` 不用 `MenuItem`**：弹层内 MenuItem / Selectable 点击会关闭父弹层（ImGui 1.92 `SelectableEx` 自动关闭），TreeNode 不会；`SpanAvailWidth` 整行可点，悬停底色走主题 `ImGuiCol_HeaderHovered`（与 MenuItem 同源令牌）。`###cat_N` 后段固定 ID，不随语言变。
- **D-E 搜索态平铺**：过滤非空 → 跨分类按登记序平铺（Unity 同款）；过滤条件与分组视图共用同一次收集（`addable`），两视图结果集恒等。分类名不参与匹配（范围外，可后续加）。
- **D-F 原型同步而非只改引擎**：原型是真人目检基线，弹层画成 8 收起组 + 展开末组「UI 与音频」。首版按「AI 与移动」8 项展开得高 514，`py = 502 − 514 − 40 = −52` 压到页签栏——改为展开 2 项的末组（高 332，`py = 130`），弹层文本 y 157–450 落在面板主体内。

## 5. 验收（机器面）

| # | 判据 | 结果 |
|---|---|---|
| 1 | 单测 `TestComponentCategories`：38 项归属逐项核对 + 默认 `Other` + 8 具名分类非空 + `Other` 恒空 + 登记序首/中/尾抽查 | ✅ engine-tests **36,765**（+88 = 1 + 38×2 + 1 + 8 + 1 + 1） |
| 2 | l0（增量构建 + ctest 四项 + 冒烟） | ✅ **10/10**（43.8s）；构建 `-Wall -Wextra -Werror=return-type` 零警告 |
| 3 | l1（改动面 ed-inspector / ed-i18n / sim → quick 九步 + 受影响 14 步 + 金回放三档） | 见 §5.1 |
| 4 | 文案：zh/en 键集一致（`check_alignment`，在 ctest script-tests 内）；text-parity inspector 模块归零 | ✅ script-tests 2,157 · parity `(a) inspector` 0 失败 |
| 5 | 原型：`build-prototypes.mjs` 生成 + `--audit --strict` | ✅ rc=0；仅 `prototype-inspector.svg` 变动 |
| 6 | **真机截帧**（弹层无回归步驱动，单测全绿≠可用）：临时埋点（`LEMON_DEV_ADDCOMP` 触发自动选中 + 自动开弹层，核实后已还原、diff 与埋点前逐字节一致）× `--frames 120 --screenshot` 于 `demo/td-author-path` 临时拷贝 | ✅ 三态皆如设计：收起 = 8 组行 + 右端计数（TowerA：核心 2 / 渲染 4 / 动画 3 / AI 与移动 8 / 战斗 6 / 成长与物品 6 / 关卡与流程 2 / UI 与音频 2，正确扣除已挂 SpriteRenderer / Shooter）；展开 = `▾ AI 与移动` 下 8 子项缩进、其余组不动、脚注在底；搜索 `light` = 平铺 `Light2D` + 脚注。三次运行 exit 0、零 WARN/ERR。截帧 `/tmp/lemon-addcomp-check/shot{0,1,2}.png`（临时，不入库） |

### 5.1 l1 / l2 记录

- **l1**（`--skip-build`，改动面 ed-inspector / ed-i18n / sim → quick 九步 + 受影响 14 步 + 金回放三档；4m20s）：回归 **20/23**，`smoke-ui`（`pill=0/1/1`）/ `smoke-assets`（picker 27/35）/ `smoke-ui en`（`pill=0/1/1`）三步红（各重试两次均红）；**金回放三档 3/3 零重录**。
- **隔离复跑**（`tools/editor-regression.sh --only <id>`）：三步**全部 PASS**（exit 0）。三步均不触及本批改动面（视口工具胶囊点击 / 文件对话框内部），同一二进制在 l0 与隔离复跑中皆绿；红出现在机器有并发活动时段——胶囊检查依赖逐帧注入的鼠标位置（`EditorAppSmoke.cpp:903-906` 登记「实跑 pill=0 假红」时序约束），判定为**环境干扰**，非本批引入。
- **l2**（`tools/gate.sh l2 --skip-build` → `ci-daily` 全量，12:09:58 起跑，约 12 分钟）：**rc=0**——回归 full **51/51**（l1 红过的 `smoke-ui` / `smoke-assets` / `smoke-ui en` 在全量中皆绿，坐实环境干扰）· bench-survivor **83 fps**（≥65）· bench-lights **235**（floor 55）· bench-td-flow multi/single OK（nav_avg 0.038 / 0.042 ms）· 金回放三档 **3/3**。日志 `build/ci-reports/2026-12-01.log`（第 199 行起）。

## 6. 视觉验收（并入统一走查清单 §H）

见 [2026-11-30-walkthrough-m15.md §H](./2026-11-30-walkthrough-m15.md)。目检重点：组头三角 / 计数对齐 / 展开缩进 / 悬停底色 / 搜索态平铺 / zh·en × 四档缩放。

## 7. 遗留与观察

- **`text-parity.check.mjs` 本批前已红 41 项**（批⑭⑮欠账，见 T0 #8）：不在任何门禁内，所以未拦住。建议单开清账批，并评估把该校验挂进 l0。
- `docs/Plans/M15/M15.md` 状态行仍写「批⑮ 🔄 实施中」（AGENTS.md 已是 ✅）——本批改为 ✅ 指针；批次表仍缺 ⑮ 行（未补，留给批⑮ 落账）。
- 弹层内子项无图标（原型有、引擎现无）：批⑨ 残差，未在本批处理。
