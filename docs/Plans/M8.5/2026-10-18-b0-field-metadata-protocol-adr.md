# 批⓪ —— 字段元数据协议 ADR（M8.5 设计定形与文档落账）

Status: done ✅（2026-10-18 当日闭环——五件落账、互链自检过；零代码改动，构建/测试零跑动）

> 主题：M8.5 ②③ 的协议级拍板——C# 脚本字段如何声明（attribute）、如何过边界（manifest 导出 + 双态读写）、值住在哪（编辑态影子值袋）、如何序列化（`scripts[].fields`）与装载（attach_ex）。设计本体见 [ADR-020](../../ADR/ADR-020-Script-Field-Metadata-Protocol.md)，本文件只记执行清单与探查依据。

## 1. 输入与依据

- 用户拍板链：2026-10-14 M8.5 立项（"字段元数据协议 = 协议级拍板需 ADR"，[DevLog](../../DevLog/2026-10-14-new-script-flow-and-m85-registration.md) §3）→ 2026-10-17 执行序（M8 走查后启动）→ 2026-10-18 开工令（本批与 M8 真人走查窗口并行——纯文档批无代码交叠）。
- 两路代码探查（2026-10-18，子代理只读）：A = 脚本边界（vtable 60 槽三件套惯例 / 注册契约 / ScriptBox / 场景序列化 / 热重载 / SDK 布局 / 事件通道先例）；B = 编辑器与资产（ComponentRegistry 元数据 / DrawField 分派 / Undo 双轨 / GUID 体系 / 手填 GUID 痛点 / prefab 序列化 / Play 态 Inspector）。承重事实另行人工抽查核对（vtable 尾槽 60 `ScriptHost.h:202`、`SceneArchive.cpp:184-192` scripts 段、`Behaviours.cs:107-145` 注册、FieldType 14 值 `ComponentRegistry.h:18-33`）。
- 关键发现（定形支点）：**编辑态无 C# 活体实例**（`EditorContext.cpp:403-420` 只在 EnterPlay 装配）⇒ 编辑态字段值必须有 C++ 侧宿主 ⇒ 影子值袋（ADR-020 D3）。

## 2. 执行清单

| # | 件 | 动作 | 状态 |
|---|---|---|---|
| T1 | [ADR-020](../../ADR/ADR-020-Script-Field-Metadata-Protocol.md) | 新建：三行头 + 背景 9 条（带文件行号锚）+ 决策 M1–M6（三层数据模型/声明面与类型族/manifest 导出/影子值袋/边界读写与装载/编辑器集成）+ 拍板项 D1–D8（含被否方案）+ 后果与风险（金回放零重录预期 + 防线清单）+ Non-goals + 关联 | ✅ |
| T2 | [M8.5.md](./M8.5.md) | 新建总览页：Status planned（批⓪ 勾销）+ 现状盘点 14 项 + 批次表 ⓪–⑥ + 排序与可调点 + 验收映射 + 架构债对表（#M23 记账 60→64） | ✅ |
| T3 | [04-CSharp-Scripting §2.1](../../EngineDesign/04-CSharp-Scripting.md) | M8.5 批⓪ 注记（协议定形 blockquote：三层数据模型 + fields 序列化形态 + D1–D8 待追认） | ✅ |
| T4 | [05-Editor §5](../../EngineDesign/05-Editor.md) | C# 脚本 Inspector 行补 ADR-020 链接与影子值袋/双态要点 | ✅ |
| T5 | [06-Asset-Pipeline §1](../../EngineDesign/06-Asset-Pipeline-Out-of-Box.md) / [08-Development-Roadmap §0](../../EngineDesign/08-Development-Roadmap.md) | 06：M8.5 ③ 注记补 ADR-020 链接；08：M8.5 行排序列改"批⓪ ADR 落账"口径 + 文首立项注记补一句 | ✅ |
| T6 | [DevLog 决策条目](../../DevLog/2026-10-18-m85-b0-field-metadata-adr.md) | 新建（事件/探查/定形要点/落账） | ✅ |

## 3. 验收（对照 M8.5.md §2 批⓪ 行）

- ADR-020/M8.5.md/批文件/DevLog/分册注记五件落账 ✅。
- 互链自检（ADR↔04↔05↔06↔08↔Plans↔DevLog 相对链接无死链）✅。
- 零代码改动（构建/回归零跑动，基线数字不动——full 26 / 单测 35,012 / script-tests 1,918 / vtable 60）✅。

## 4. 遗留与移交

- **D1–D8 待用户追认**（ADR-020 拍板项表）：追认点 = 批① 开工前；有异议按 ADR 勘误注回写而非静默改。
- 批① 起代码批次按 [M8.5.md](./M8.5.md) §2 开工；批① 为最大批，超限拆 ①a/①b（§2 注）。
- M8 收口（真人走查 + 08 勾销）仍为用户窗口项，与批① 开工的先后建议见 M8.5.md §3。
