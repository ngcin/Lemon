# 2026-11-22 —— M10 UiDx 立项对标（yami / EZ）与 ADR-014 相容性预检

**事件**：用户发起 UI 线外部对标——yami-rpg-editor（RPG Maker 式无代码编辑器，`~/GameProjects/`）全功能盘点 vs Lemon，及"与 EZ Engine RmlUi 集成对齐"的可行性与规划；拍板**先写入文档规划**（开工令未下）。

## 对标结论（三点）

1. **RmlUi 生态主流 = 手写 RML/RCSS + 热重载**，官方无编辑器（维护者在 RmlUi #212 明确"编辑器可行但不提供"，建议以 DebuggerPlugin 改造起步）。生态尝试均为半成品：kinbei/RmlUiEditor（demo 级）、lumixengine_rml（WIP）、UnravelEngine（自有 WYSIWYG，最完整开源先例）。
2. **全拖拽 WYSIWYG 在 CSS 系 UI 上做不好的根因**：RML/RCSS = CSS 级联 + flexbox 约束求解，同一视觉状态多写法等价、反向生成样式无干净策略；yami/UMG/UI Builder 类编辑器全部基于"锚点+绝对定位"模型才成立。**结论：不做拖拽设计器**（与 ADR-014 D7 砍单互证）；若将来美工流程卡住，正确桥 = Figma 导出（Coherent Gameface 先例，单向生成无反向策略问题）。
3. **EZ 模式 = 手写 + 三件套**（编辑器实时预览 / Blackboard 声明式绑定 / `ezRmlUiMainMenuComponent` 零代码组件）+ ezTranslate 本地化。Lemon 现状：热重载、事件队列、模板克隆、IME 等底盘已达标；缺的是**预览（仅 Play 中渲染）、绑定（零）、组件库（零）、游戏文本本地化（零）**，另有 ADR-014 D5（RtUi 通道去留）悬置。

## ADR-014 相容性预检（结论：不动母法，走自有管线）

- RmlUi 6.3 DataModel 源码虽随 Core 编入（`cmake/Dependencies.cmake:107-120`），但**方案零消费 datamodel**——ADR-014 拒用理由（上游 #748 无 late binding、rbfx 桥腐化）不受挑战。
- 绑定层 = **push 方向**：C# 产 BindText/BindAttr op（尾加 op 种类，走既有 staging arena 通道），引擎装载期单遍 DOM 走查建 key→元素绑定表；无 pull 回调（hostfxr 无回调纪律不变）；**vtable 预估 0 新增**（拆表线 72 余量 9 保持）。两-way 写回走 M3 事件队列既有通路。
- UiKit = L2 资产 + SDK 通用控制器（零 L1、零引擎 C++），是 ADR-014"机制之外默认答案 = 资产"防蔓延墙的正向示范。
- 按 D2"新增须矩阵加行 + ADR"：M2 op 尾加 + 本地化钩子 → 追认后落 **ADR-023（拟）**；05/08/06 注记义务清单见批⓪ §7。

## 落档

- [Plans/M10/M10.md](../Plans/M10/M10.md)（枢纽页，Status: planned，待开工令）
- [Plans/M10/2026-11-22-b0-design-and-kickoff.md](../Plans/M10/2026-11-22-b0-design-and-kickoff.md)（批⓪ 设计：现状核实 ×10 / 机制提案 ×5 / T1–T3 微验证 / D1–D10 / 测试计划）
- 估 6 批 / 10–14 工作日；执行序排在 M7b 批⑥+⑨ 收官之后，无代码耦合可并行评估。
- WIP.md 不动（只记当前态；M10 未开工）。
