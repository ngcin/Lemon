# M10 批⓪ —— UiDx 设计定形与开工（预览 / 声明式绑定 / UiKit / 本地化）

Status: done（**2026-11-22 当日收官**——设计先行落稿 + 同日开工令：D1–D10 按 [ADR-023](../../ADR/ADR-023-M10-UiDx-Binding-Preview-Localization.md) 落账（整批按本页提案默认；D8 推荐案标注、用户保留否决权）；**T1 ✅ 成立**——`data-lemon-*` 属性保留性 RmlUi 6.3 源码三链实证（通用 handler 全量透传 / DataModel 附着唯一入口 = `data-model` 属性 / 花括号文本 `data-text` 标签 inert），D2 钉板 `data-lemon-bind` 系、fallback 不触发，顺手坐实批④ 装载后 DOM walk 替换可行；**T2 → 批②**（建表耗时/内存随 smoke 实测钉 09）、**T3 → 批①**（预览隔离属批① 范围）——微验证清单§4 按此归批销账；[落账 DevLog](../../DevLog/2026-11-22-m10-b0-ratify-and-b2-go.md)）

## 1. 目标与范围

把 UI 线作者体验对齐 EZ Engine 模式（手写 RML + 三件套：实时预览 / 声明式绑定 / 零代码组件库），并收口 ADR-014 D5 悬案。**母法 = [ADR-014](../../ADR/ADR-014-Game-UI-RmlUi-Integration.md)**：M1–M8 机制契约冻结不动，L0–L3 分层不动，D7 红线不动；本段全部产出要么是 **L1 既有机制的消费者**、要么是 **L2/L3 资产与 SDK 面**、要么是**编辑器侧能力**。唯一触碰契约面的动作 = M2 op 种类尾加 + M1 补章式注记，按 D2"新增须矩阵加行 + ADR"走 ADR-023。

**不做清单（沿 ADR-014 D7，本段再次确认）**：可视化 UI 设计器 / 元素树属性编辑面板 / UI 时间轴动画编辑器 / RmlUi datamodel 依赖 / 行内 IME 富编辑 / 列表虚拟化 / Play 中 UI 可视化 diff / M4 拖放（波3，剑阁/ARPG 立项前）/ 手柄 UI 导航（M7 登记，Steam 触发）。

## 2. 现状盘点（2026-11-22 代码核实）

| # | 事实 | 佐证 | 含义 |
|---|---|---|---|
| 1 | RmlUi 6.3 锁定，DataExpression/DataModel 随 Core 编入但引擎零消费 | `cmake/Dependencies.cmake:107-120`（RMLUI_SHELL/SAMPLES/TESTS OFF）；`Engine/Ui` 无 DataModel 引用 | 方案不消费 datamodel；无新依赖、无编译面变化 |
| 2 | RmlUi 仅 Play 中渲染；非 Play 装载只"备好" | `Editor/Interaction/ViewportRenderer.cpp:610/634/648`（仅 `ctx.Playing()`）；`Editor/App/EditorAppUiBridge.cpp:31-44` | 批① = 补非 Play 渲染分支 + 输入注入 |
| 3 | C# API 纯命令式 8 op（Show/Hide/SetText/SetAttr/SetClass/SetStyle/SetInnerRml/SetItems）+ Apply 批量提交，同值去重 | `Engine/Scripting/dotnet/Lemon.SDK/GameUI.cs:98-124`（s_lastSent）；`Engine/Ui/UiBridge.h:73-75`（kUiOpsPerFrame=256/64KB） | 绑定 op 走同一 arena 通道，去重已有基建 |
| 4 | 双档热重载：rml 全量重挂（清样式缓存 + DocumentReloaded 事件）/ rcss 保 DOM | `Editor/App/EditorAppActions.cpp:180-199` | 批② 绑定表重建挂钩 DocumentReloaded |
| 5 | 事件通路：data-event → 文档级 Click/Change/Submit 监听 → UiEventC → `UI.Events.Subscribe` | `Engine/Ui/UiSubsystem.cpp:267-269/291` | 两-way 绑定的写回 = M3 既有通路，零新机制 |
| 6 | SetItems 模板克隆：`<ui-template data-name>` 原型 + data-field 契约 + 稳定 key | ADR-014 M2 行（③c 实现修订注记） | 批③ ItemGrid 直接消费 |
| 7 | 游戏侧本地化缺失：无 .rml 文本钩子、.tab 无 locale 列、SDK 无 Tr | `Editor/Localization/` 仅 chrome i18n（zh-CN/en JSON 回退链） | 批④ 全新小面，回退语义对齐编辑器先例 |
| 8 | 模板胶水现状：vs-survivor PlayerHud 每帧 SetText×4+SetAttr+Apply 轮询 | `Templates/vs-survivor/Scripts/PlayerHud.cs:35-48`；GameFlow.cs:66-75 预装载七文档 | 批② 门禁重构样本 |
| 9 | 输入注入通路（Play 态）：指针 RT 像素换算 + 键盘差分 + SDL tap 转发 | `Editor/App/EditorAppUiBridge.cpp:51-80`；`Editor/App/EditorApp.cpp:196` | 批① 复用，需解 Play 门控 |
| 10 | 基线：回归 full 42 / 单测 35,903 / vtable 63（拆表线 72）/ 金回放三档零重录；UI 状态不入 StateHash、UI 交互不入输入快照 | WIP 2026-11-20 口径；ADR-014 C# 形态节 | 本段沿用：金回放零重录为门禁不变量 |

## 3. 机制提案

### 3.1 批① 非 Play UI 实时预览（G1，EZ 对标点 1）

- **形态**：GameView 现有卡片（三选一）扩为第四选"Ui 预览"（或独立小面板，批⓪ 评审定）。选中时：非 Play 也渲染 gameRT 动态块，但**只渲 origin=Edit 文档**（Play 文档通道 A 装载语义不参与）；dp 缩放用 `SetDpReferenceHeight` 现值。
- **输入**：悬停/点击复用 `EditorAppUiBridge.cpp:51-80` 指针通路（解 Play 门控 → 卡片态门控）；键盘不注入（预览以视觉验收为主，提交制文本输入属 Play）。
- **边界**：不改"GameView=Play 时即游戏画面"语义（[05-Editor](../../EngineDesign/05-Editor.md) 修订注记随批①：新增"Ui 预览为编辑器特权视图，独立于 GameView Play 语义"）；EnterPlay 归位语义（M1 补章 R2 清场）不回归——预览装载即现有 Edit 期装载，同一路径。
- **热重载**：已有双档机制直接生效 → "改文件立即见效"零新增代码，只差可见。

### 3.2 批② 声明式绑定层（G2，核心批；EZ Blackboard 的 Lemon 等价物）

**方向 = push（D1）**：C# 是唯一产出者，引擎是 key 解析器。无 pull 回调（hostfxr 无回调纪律不变），vtable 预估 0 新增。

- **文档侧**：元素携带绑定声明属性：
  - `data-lemon-bind="hp"` → 文本绑定（等价 SetText）
  - `data-lemon-bind-attr="value|hp"` → 属性绑定（等价 SetAttr，`属性名|key` 语法）
  - `data-lemon-bind-class="active|dead"` → 类切换（等价 SetClass，可选，评审定是否 v1 收入）
- **装载期**：UiSubsystem 对文档 DOM **单遍走查**建绑定表 `{ key → (Element*, opKind, attrName) }`；`DocumentReloaded` → 重建（热重载保活）；Unload 随文档释放。key 语义只活在文档与 C# 两侧（M2 既有原则：引擎只认数量与转发）。
- **op 面**：op 枚举尾加 `BindText / BindAttr` 两种（同 arena 字节流，走现有 PullOps 预算）；引擎侧解 key → 元素并施加，未命中 = 响亮 warn + stats 计数（M2 响亮失败同款）。
- **C# 侧**：SDK `UiModel` 基类——脚本覆写 `OnFill(UiBindBuffer b)`，`b.Text("hp", v)` / `b.Attr("hp","value",v)`；基类逐 key 缓存上次值，**同值不产 op**（去重从 SetText 逐 op 升级为逐 key，稳态帧零 op）；`UI.Bind(doc, model)` 注册，文档 Hide/Unload 自动解绑。
- **写回（两-way）**：零新机制——输入元素 change/submit 事件经 M3 队列到 C#，脚本更新模型字段，下一帧 push 生效。
- **列表（D4）**：v1 不做行内绑定，列表场景 = SetItems 全量重灌（M2 现状已够，品类屏幕 <1k 元素）；行内 key 寻址（`row.<stableKey>.<field>`）登记为 ② 后置项，触发 = 实测重灌成热点。
- **诊断**：绑定表建表期 warn（key 重复/属性语法坏）+ 运行期 warn（未命中 key）+ `UI.BindingStats(doc)` 查询（⑤ 汇总入口复用）。

### 3.3 批③ 零代码 UiKit 组件库（G3，EZ `ezRmlUiMainMenuComponent` 对标点）

- **定位（D7）**：**L2 资产（纯 .rml/.rcss，主题 token 换皮）+ SDK 通用控制器（可复用 C#，非引擎 C++、非新机制）**——ADR-014"机制之外默认答案 = 资产"防蔓延墙的正向示范件。
- **五件套**（成对资产：.rml + .rcss + 控制器 + 绑定约定）：MainMenu（开始/继续/设置/退出，流程状态机档1 消费）、PauseMenu（模态 + M7 让出门）、PlayerHud（血条/资源条/波次横幅，绑定式）、DialogBox（提交制文本输入档 + 选项列表）、ItemGrid（SetItems 模板克隆 + 图鉴/背包双用法）。
- **分发**：`Templates/Shared/UiKit/` + 项目向导勾选项（blank/vs/TD 三分支均可见）+ vs-survivor/TD 模板换用（回归门禁）。
- **验收语义**：向导勾选 UiKit 后**零手写**得到主菜单+暂停+HUD；`Engine/` 零 diff。

### 3.4 批④ 游戏文本本地化（G4，EZ ezTranslate 对标点）

- **机制（D6）**：UiSubsystem 装载后对文本节点做 `{{tr:key}}` token 替换（装载期一次，不逐帧）；语言切换 = `SetLocale` op → 全文档重灌（ReloadAllDocuments 现成机制）。
- **数据源**：.tab locale 表（`key,text_zh,text_en` 列约定，guid 寻址同 ADR-012 表轨）；SDK `Localization.Tr(key)` 镜像同一张表（动态 SetText 用）。
- **失败语义**：缺 key → warn 一次 + 回退原文（对齐编辑器 i18n 回退链先例，[Localization.h](../../../Editor/Localization/Localization.h)）；表缺列 → 响亮红字。
- **M2 矩阵影响**：文本替换属装载行为不是新机制；SetLocale 是 op 尾加（与 BindText 同批入 ADR-023）。

### 3.5 批⑤ 调试与悬案收口（G5，EZ CVar 调试器对标点）

- `UI.Dump(doc)` → Console 输出元素树文本（引擎侧走查探针扩展，TryGetElementText 同族；**不做编辑器面板**——ADR-014 砍单面规避）。
- 绑定诊断汇总入口（复用 ② stats）。
- **D8 执行**：RtUi ImGui 卡片通道去留按批⓪ 拍板落（ADR-014 D5 悬案收口；候选案：退役卡片直画、保留 `Ui.Set`→文档桥或全退役，评审定）。
- 手柄导航维持登记（D9）。

## 4. 微验证清单（开工首日，零门禁影响）

- **T1 data-* 属性保留性**：无 datamodel 附着时，RmlUi XML 解析对 `data-lemon-*` 属性是否原样入 Element attribute map（`GetAttribute` 可读）。不成立 → fallback 自有命名 `lemon-bind`（避开 data- 保留语义），属性名最终随 T1 结果钉板。
- **T2 绑定表内存/耗时**：500 元素级文档单遍走查建表 <1ms、表内存 <64KiB（ADR-008 预算口径对齐）；不达标 → 走查范围收窄到带绑定属性的子树。
- **T3 非 Play 渲染隔离**：Edit-origin 文档在非 Play 渲染分支下与 Play 态像素一致（同一 RenderInterface 无分叉）；发现分叉 → 预览通道单独标记，禁止双路径渲染实现。

## 5. 测试计划

| 冒烟 | 载体 | 断言要点 |
|---|---|---|
| `--smoke-uipreview` | 批① | 装载 Edit 文档→截帧；改盘→热重载→二次截帧 diff（关键像素变）；非 Play 点击命中原素（事件到 C# 队列）；进/退 Play 归位语义不变（ExitPlay 逐字节复用） |
| `--smoke-uibind` | 批② | 绑定表建表 key 计数；值变→op→DOM 文本/属性断言（探针）；稳态 60 帧 op 计数=0；未命中 key 响亮 warn 恰 N 例；DocumentReloaded 后绑定表重建仍通 |
| `--smoke-uiloc` | 批④ | zh/en 切换→关键文本双断言；缺 key 回退原文 + warn 恰 1 例；SetLocale 后模态/层序不变 |
| script-tests | 批②③④ | UiModel 去重逐 key 单测 / UiKit 控制器事件路由 / Tr 表取值 |
| 门禁 | 全段 | 回归 full 42→**45**（+三冒烟）/ 单测绊线续抬 / **vtable 63 零新增实证** / 金回放三档零重录（UI 不入 StateHash 不变量）/ bench-survivor 维持 |

防假 PASS 参照批⑨ 先例：uibind 加"断言绑定确实生效"的正向像素/探针双闸，禁止只断言"没报错"。

## 6. 架构债对表

见枢纽页 §5。要点：vtable 预估 0 新增（push 方向）；#L39 不触发；ADR-014 D5 悬案本段收口；列表虚拟化不触发（D4 范围限制）；防蔓延墙正向示范 = UiKit 零 L1。

## 7. 文档注记义务（追认后随批落）

- **ADR-023（拟）**：M2 op 尾加（BindText/BindAttr/SetLocale）+ 绑定表机制 + 本地化钩子 + D1–D10 权威文本；ADR-014 状态行加"M10 扩展见 ADR-023"注记（只增不改原则 = 注记不改原文）。
- **05-Editor**：Ui 预览卡片修订注记（批①）。
- **08-Roadmap**：M10 行登记 + 判据表（批⓪ 追认时）。
- **06-Asset**：.tab locale 列约定 + UiKit 资产族登记（批④/③）。
- **DevLog**：每批机器面收官同日条目（惯例）。

## 8. 关联

[枢纽页](./M10.md) · [ADR-014](../../ADR/ADR-014-Game-UI-RmlUi-Integration.md) · [ADR-012](../../ADR/ADR-012-Config-Table-Dual-Track.md) · [05-Editor](../../EngineDesign/05-Editor.md) · [06-Asset](../../EngineDesign/06-Asset-Pipeline-Out-of-Box.md) · [09-Testing](../../EngineDesign/09-Testing.md) · [对标与预检 DevLog](../../DevLog/2026-11-22-m10-uidx-planning-adr014-precheck.md) · [M6b](../M6b/M6b.md)
