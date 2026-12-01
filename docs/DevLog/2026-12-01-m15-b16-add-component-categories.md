# M15 批⑯ 收口 —— 「添加组件」弹层分组折叠（组件分类）

- 日期：2026-12-01。批文件 = [2026-12-01-b16-add-component-categories.md](../Plans/M15/2026-12-01-b16-add-component-categories.md)。用户当日提出「编辑器的添加组件列表太多了，可以考虑一下分类」；一轮 check-in 三项按推荐拍板（分组折叠树 / 注册表加 category 字段 / 直接实现）。
- 状态：**✅ 机器面收口 2026-12-01**（单测 36,765（+88）· l0 10/10 · l1 20/23 + 金回放 3/3（3 步环境红隔离复跑绿）· **l2 `ci-daily` rc=0（full 51/51）** · 原型 `--audit --strict` rc=0；视觉验收并入[统一走查清单 §H](../Plans/M15/2026-11-30-walkthrough-m15.md)；未提交）。

## 1. 落地清单

| 面 | 改动 |
|---|---|
| 内核 | `Engine/ECS/ComponentRegistry.h`：新增 `enum class ComponentCategory : uint8_t`（Core / Rendering / Animation / AiMovement / Combat / Progression / LevelFlow / UiAudio / Other，枚举序 = 弹层分组序）；`ComponentMeta` 尾部追加 `category = Other`。`Engine/Components/ComponentCatalog.cpp`：7 个 `REGISTER*` 宏加 `cat` 参数，38 处登记逐项归类（归属表见批文件 §3）。登记序 / id 契约不动 |
| 编辑器 | `Editor/Panels/InspectorPanel.cpp`：`CategoryLabel()`（`insp.cat.*`）；「添加组件」弹层改为按分类的 `TreeNode` 折叠组——每次打开重置为收起（`addCompCatOpen` 清零）、组头 `SpanAvailWidth` 整行可点且不关弹层、右端 13px `kTextDim` 可添加计数、空组隐藏；搜索非空时跨分类平铺（与分组视图共用同一次 `addable` 收集） |
| 文案 | `Editor/Strings/{zh-CN,en}/inspector.json`：`insp.cat.*` 9 键；`docs/EditorUI/text-parity-inspector.md` 入「保留」（91 → 100 键）、`text-parity.md` 统计表 inspector 行与合计 +9 |
| 原型 | `docs/EditorUI/panels.mjs` 弹层改分组（8 收起组 + 展开末组）；重生成 `prototype-inspector.svg`（几何核实：弹层文本 y 157–450 落在面板主体 0–502 内） |
| 测试 | `tests/engine/EcsTests.cpp`：`TestComponentCategories()`（+88 checks） |
| 文档 | 批文件 · 本 DevLog · 走查清单 §H · M15.md · AGENTS.md / WIP.md / milestone-status / user-windows · 03 / 05 设计文档注记 |

## 2. 关键取舍

- **分类放注册表**（而非编辑器侧映射表）：登记处即分类处，新增组件漏归类 = 单测期望表行数对不上 → 红。`editorMeta` 已是编辑器元数据进内核注册表的先例。
- **组头用 TreeNode**：ImGui 1.92 弹层内 `MenuItem` / `Selectable` 点击会关闭父弹层，`TreeNode` 不会；展开态以 `SetNextItemOpen(…, Always)` + 返回值回写显式镜像，不碰弹层窗口 `StateStorage`。
- **每次打开重置为收起**：用户诉求是「太长」；若日后要「记住展开」只需去掉清零一行。
- **与预览的两处归属修正**（已报用户）：「其他 1」→「核心 2」（Hierarchy 未受保护，与 Velocity 同归核心）；IncrementalState（rate / multiplier / cached）→ 成长与物品。

## 3. 验证

- 构建：`cmake --build --preset mac` exit 0，`-Wall -Wextra -Werror=return-type` 零警告。
- l0：10/10（ctest 4/4 · 冒烟；43.8s）。
- engine-tests：**36,765** checks（36,677 + 88）；script-tests 2,157 持平。
- l1：回归 20/23（`smoke-ui` / `smoke-assets` / `smoke-ui en` 三步环境红——不触及本批改动面、同一二进制在 l0 与 `--only` 隔离复跑中皆绿；胶囊检查依赖逐帧注入的鼠标位置，源码登记过「pill=0 假红」时序约束）+ 金回放 3/3 零重录；4m20s。
- **l2（`ci-daily` 全量）：rc=0**——回归 full **51/51**（含 l1 红过的三步，全绿）· bench-survivor 83 fps · bench-lights 235 · bench-td-flow OK · 金回放三档 **3/3**。
- 原型：`node docs/EditorUI/build-prototypes.mjs` ok；`--audit --strict` rc=0。
- 文案：`text-parity.check.mjs` inspector 模块 0 失败（总 51 → 41，余 41 项全为批⑭⑮欠账）。
- 真机截帧（弹层无回归步驱动）：临时埋点自动开弹层 + `--screenshot`，收起 / 展开 / 搜索三态皆如设计（批文件 §5 #6）；埋点已还原，`git diff` 与埋点前逐字节一致，重建后 l0 10/10 复核。

## 4. 发现（非本批引入）

1. **`text-parity.check.mjs` 在本批前已红**：chrome `menu.*` 14 键 + `pref.*` 11 键未归类、6 个已删 `menu.*` 键仍在表、hierarchy `hier.create*` / `hier.ctx_create_*` 6 键表里有 json 无。该校验不在 l0/l1/l2 门禁内，批⑭⑮落账时漏了。建议单开清账批，并评估挂进 l0。
2. `docs/Plans/M15/M15.md` 状态行仍写「批⑮ 🔄 实施中」、批次表缺 ⑮ 行（AGENTS.md 已是 ✅）。
3. 原型检查器页的弹层此前为平铺列表；本批已同步为分组。弹层子项图标（原型有、引擎无）为批⑨ 残差，未处理。
