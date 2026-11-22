# ADR-023：M10 UiDx——声明式绑定 / 非 Play 预览 / 本地化（ADR-014 扩展）

- 日期：2026-11-22（M10 批⓪ 设计定形 + T1 微验证钉板 → 同日开工令落账）
- 状态：**已采纳**（D1–D10 按 [M10 批⓪](../Plans/M10/2026-11-22-b0-design-and-kickoff.md) 提案整批落账，2026-11-22 用户开工令"先提交然后开始实现"；D8 为推荐案标注、用户保留否决权；T1 实证推翻 fallback 详见 §D2。ADR-014 母法契约不动，本 ADR = 其 M2 矩阵尾加与注记扩展）
- 影响：[ADR-014](./ADR-014-Game-UI-RmlUi-Integration.md)（状态行注记"扩展见本 ADR"）、[08 §0/§2](../EngineDesign/08-Development-Roadmap.md)（M10 行登记）、[M10.md](../Plans/M10/M10.md)（枢纽页）、04/05/06/09 分册注记随对应批落（② UiModel 章 / ① 预览卡片 / ④ .tab locale 列 / 各批冒烟步）

## 背景

1. 用户发起 UI 线外部对标（2026-11-22，yami-rpg-editor / EZ Engine）：RmlUi 生态主流 = 手写 RML + 热重载，全拖拽 WYSIWYG 在 CSS 级联上无干净反向策略（yami/UMG 类全基于锚点+绝对定位）——**不做拖拽设计器**（与 ADR-014 D7 砍单互证）。EZ 模式 = 手写 + 三件套（实时预览 / Blackboard 声明式绑定 / 零代码组件）+ ezTranslate 本地化。
2. Lemon 现状（批⓪ §2 代码核实 ×10）：热重载/事件队列/模板克隆/IME 底盘已达标；**缺**预览（RmlUi 仅 Play 中渲染，`ViewportRenderer.cpp:610/634/648`）、绑定（零）、组件库（零）、游戏文本本地化（零）；另有 ADR-014 D5（RtUi 通道去留）悬置至今。
3. ADR-014 相容性预检（DevLog 2026-11-22）：方案**零消费 datamodel**（上游 #748 无 late binding 拒用理由不受挑战）；绑定/本地化走自有管线 = M2 op arena 通道尾加 + 装载期 DOM 走查，**vtable 预估 0 新增**（拆表线 72，余量 9 保持）。

## 决策

### 段形（六批）

⓪ 设计定形（本 ADR）→ **② 声明式绑定（价值核心，关键链首位）** → ③ 零代码 UiKit → ① 非 Play 实时预览 ∥ ④ 本地化（独立可并行）→ ⑤ 调试与悬案收口。执行序排 M7b 批⑥+⑨ 之后，无代码耦合可并行。

### D1–D10（权威文本）

| # | 决策 | 内容 |
|---|---|---|
| D1 | 绑定方向 = **push** | C# 是唯一产出者，引擎是 key 解析器。op 尾加 `BindText / BindAttr`（同 32B `UiOpC` arena 通道，strCount=3：doc/key/value）；**无 pull 回调**（hostfxr 无回调纪律不变）；vtable 0 新增为批② 出口实证义务。两-way 写回 = M3 事件队列既有通路，零新机制 |
| D2 | 属性命名 = `data-lemon-bind` 系 | **T1 实证成立（2026-11-22，RmlUi 6.3 源码三链核实）**：① 通用元素 handler 全量透传属性（`XMLNodeHandlerDefault::ElementStart` → `Factory::InstanceElement` → `Element::SetAttributes` 纯 map 写入，无 data- 特判）；② data view/controller 仅存在于 `DataModel` 实例内，而 DataModel 附着**唯一入口 = `data-model` 属性**（`Element.cpp:2205-2217`）——无 data-model 文档中 `data-lemon-*` 是惰性属性，`GetAttribute` 可读；③ 花括号文本仅打 inert `data-text` 标签（`Factory.cpp:390`），原文保留 DOM。fallback `lemon-bind` 不触发。**属性集 v1**：`data-lemon-bind="key"`（文本）、`data-lemon-bind-attr="attr\|key"`（属性）；class 绑定 v1 不做（加/删布尔语义不映射 push 串——需要时走 SetClass 直写） |
| D3 | 绑定表生命周期 | **装载期构建**（Load{FromMemory,FromFile} / ReloadDoc 成功路径；`ReloadStyleSheet` DOM 保持→不重建）；表 = `key → 目标集`（同 key 多目标、Text+Attr 并存合法；同 (key,kind,attr) 重复 = 建表期响亮）；失效三路 = 卸载随文档（Doc 条目共存亡）+ **#H3 同构 `InvalidateBindingsUnder`**（SetText/SetInnerRml/SetItems 破坏性 op 前置失效，防绑定目标悬挂 UAF——b11a H3 同款纪律）+ DocumentReloaded 重建 |
| D4 | 列表行内绑定 v1 不做 | 列表 = SetItems 全量重灌（M2 现状，品类屏幕 <1k 元素口径）；行内 key 寻址（`row.<stableKey>.<field>`）登记后置，触发 = 重灌实测热点。**`<ui-template>` 子树不入绑定表**（原型/克隆行是 data-field 管辖面；克隆携带的 bind 属性 = inert） |
| D5 | 预览通道 = GameView 卡片 | "Ui 预览"卡片（只渲 origin=Edit 文档）+ 输入注入复用 Play 通路解门控；"GameView = Play 时即游戏画面"语义不动（05 修订注记随批①） |
| D6 | 本地化 = 装载期 token + .tab 同轨 | `{{tr:key}}` 装载期 DOM 文本节点替换（不逐帧）；.tab locale 列约定（`key,text_zh,text_en`，ADR-012 表轨同 guid 寻址）；SDK `Localization.Tr(key)` 镜像同表；`SetLocale` op 尾加 → 全文档重灌（ReloadAllDocuments 现成）；缺 key = warn 一次 + 回退原文（编辑器 i18n 回退链先例）。op 入 ADR 随批④ 实现（本 ADR 只锁形状） |
| D7 | UiKit 定位 | L2 纯资产（.rml/.rcss 主题 token）+ SDK 通用控制器（零 L1、零引擎 C++）——ADR-014"机制之外默认答案 = 资产"防蔓延墙的正向示范 |
| D8 | RtUi 通道去留（ADR-014 D5 悬案） | **推荐案：退役 ImGui 卡片直画、保留 `Lemon.Ui.Set`→文档桥兼容层**——批③ UiKit 与批① 预览就位后直画面无独占消费者，而数据桥保留 = `--smoke-template` 等既有回归断言迁移面最小。备选 = 全退役 / 全保留。⑤ 执行前用户可否决，执行落地时勾销 ADR-014 D5 |
| D9 | 手柄 UI 导航 | 维持登记（M6b #49；M7 Steam 触发），不进 M10 |
| D10 | 门禁口径 | 回归 full 42→45（+uipreview/uibind/uiloc 三步）+ **vtable 63 零新增实证** + 金回放三档零重录（UI 不入 StateHash 不变量）+ 单测/script-tests 绊线续抬 + bench-survivor 维持；防假 PASS = uibind 加绑定生效正向探针双闸（批⑨ 先例），禁"没报错"式断言 |

### M2 矩阵尾加（ADR-014 D2"新增须矩阵加行 + ADR"的兑现行）

| 面 | 内容 | 批 |
|---|---|---|
| op 尾加 | `BindText / BindAttr`（doc/key/value，strCount=3） | ② |
| op 尾加 | `SetLocale`（locale 名） | ④ |
| 事件尾加 | `DocumentLoaded / DocumentUnloaded`（装载/卸载信号，key 空）——C# 注册表 park/resume 驱动 | ② |
| SDK 面 | `UiModel`（abstract，`OnFill(UiBindBuffer)`）+ `UiBindBuffer.Text/Attr` + `UI.Bind/Unbind`——**C# 内部注册表，零边界新导出**（Apply 时 fill，模型级逐 key 去重） | ② |
| 诊断 | 建表期语法/重复响亮 + 运行期未命中响亮（复用 ContractFail 家族计数）+ `BindOpCount/BindingTargetCount` C++ 冒烟探针（非边界面） | ② |

### 注册表生命周期细则（② 实现定形，批⓪ 文字的精化）

- `UI.Bind(doc, model)`：注册即接管该文档该模型的推送；`UI.Apply()` 时对注册模型逐个 `OnFill`（fill 在 C# 内部，无跨界回调）→ 产 op 入既有 staging。
- **park/resume**：`DocumentUnloaded` → 模型 park（停推送，防卸载后逐帧响亮噪声——换场场景链的"零契约错误"回归断言依赖此语义）；`DocumentLoaded` → 自动 resume + 缓存作废。**Hide 不解绑**（隐藏文档照常推送，Show 即现值——批⓪"Hide 解绑"文字按此精化：隐藏即推送零成本且免 Show 后首帧空值）。
- 缓存作废点位与 s_lastSent 五处对齐：DocumentReloaded / Reset（换域）/ PlayReset / PullOps 丢弃路径 / DiscardPending——漏一处 = 静默丢写（批③c-2 同款纪律）。
- `UI.Unbind(model)` 显式解绑保留（行为体 OnDestroy 可选调用；不调 = park 兜底）。

## 后果与风险

- 绑定表内存/构建耗时预算（T2）：500 元素级文档建表 <1ms、表 <64KiB（ADR-008 口径）——批② smoke 实测钉 09；超标预案 = 走查收窄到带绑定属性子树（批⓪ T2 原案）。
- 双层去重（模型级逐 key + 全局 s_lastSent）：失效点位 5+1 处（+模型缓存），漏清 = 静默丢写——批② script-tests 阴/阳钉板覆盖。
- D8 执行会动 `--smoke-template` 相关断言面：⑤ 执行批内迁移，既有回归全绿为出口判据（执行前用户否决权）。
- `{{tr}}` 与 C# 侧 `{{field}}` class 占位（SetItems 模板契约）语法相邻：tr 替换只走文本节点装载期一次，class 占位仍是 SetItems 行块插值——两机制不重叠（④ 批内冒烟钉反例）。
- 金回放零重录预期不破：UI 不入 StateHash（ADR-014 既有不变量）、绑定推送不入输入快照；批② 金回放三档照跑实证。

## 范围边界（不做）

可视化 UI 设计器 / 元素树属性编辑面板 / UI 时间轴动画编辑器 / RmlUi datamodel 依赖 / 行内 IME 富编辑 / 列表虚拟化 / 行内绑定（D4 后置）/ class 绑定 v1 / 手柄 UI 导航（D9）/ Play 中 UI 可视化 diff / M4 拖放（波3，剑阁/ARPG 立项触发）/ 绑定诊断编辑器面板（⑤ UI.Dump 走 Console 文本，规避 ADR-014 砍单面）。

## 关联

- [M10.md](../Plans/M10/M10.md)（枢纽页）/ [批⓪ 设计稿](../Plans/M10/2026-11-22-b0-design-and-kickoff.md)（现状核实 ×10 + T1–T3 微验证 + 测试计划）
- [ADR-014](./ADR-014-Game-UI-RmlUi-Integration.md)（母法：M1–M8 契约 / L0–L3 分层 / D5 悬案 / D7 红线）· [ADR-012](./ADR-012-Config-Table-Dual-Track.md)（.tab 表轨）· [ADR-008](./ADR-008-Runtime-UI-Strategy.md)（预算口径）
- 08 §2 M10 行（本 ADR 落账时登记）· DevLog：[对标预检](../DevLog/2026-11-22-m10-uidx-planning-adr014-precheck.md)、批⓪ 落账条目
