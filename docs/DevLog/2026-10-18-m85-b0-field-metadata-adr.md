# M8.5 批⓪：字段元数据协议 ADR 定形落账

- 日期：2026-10-18
- 事件：用户开工令"M8.5 批⓪（字段元数据协议 ADR）"——与 M8 真人走查窗口并行（纯文档批，无代码交叠）。拍板链：2026-10-14 立项（"协议级拍板需 ADR"）→ 2026-10-17 排序 → 2026-10-18 开工。
- 结论先行：[ADR-020](../ADR/ADR-020-Script-Field-Metadata-Protocol.md) 定形——**三层数据模型（声明 attribute / manifest 导出 / 值双态两份）+ 编辑态影子值袋 + attach_ex 装载 + vtable +4 槽（60→64）**。D1–D8 待用户追认（追认点 = 批① 开工前）。

## 1. 探查（两路子代理 + 人工抽查）

- 脚本边界路：vtable 60 槽三件套惯例（尾加/register2 握手/判空降级，`ScriptHost.h:56-203` ↔ `NativeApi.cs:13-86`）；注册契约（typeId = 注册序、className 持久键 24B、同类型唯一）；热重载 = StateBag 白名单 `(类名,实体)` 键；三药方先例 = 自报表拉取（`lemon_behaviours_list` cap 倍增重试）/ 按名寻址（`tweenTo`）/ 白名单迁移（StateBag）。
- 编辑器/资产路：FieldType 14 值 + FieldHint 位集 + FieldEditorMeta 平行表；DrawField hint-then-type 分派与 u64 槽家族三口；Undo = 组件级字节快照 + IsItemDeactivated 合并、Play 禁用；GUID 体系（u64 + .meta 真源 + 低 32 位五类 + spriteId 非截断）；手填 GUID 痛点三形态（`GuidLow32` 两份异构拷贝 + 硬编码低 32 位常量）。
- 承重事实人工核对四处：vtable 末槽 60、`SceneArchive.cpp:184-192` scripts 段、`Behaviours.cs:107-145` 注册体、FieldType 枚举。
- **定形支点发现**：编辑态无 C# 活体实例（`EditorContext.cpp:403-420` 只在 EnterPlay 装配）——编辑态字段值必须有 C++ 侧宿主，直接推出影子值袋（D3）。

## 2. 协议要点（详见 ADR-020）

- **M1 三层**：`[ShowInInspector]` 声明（C#）→ manifest JSON blob 一次性拉取（C++ 按 className 缓存，behaviourNames_ 同点位失效）→ 值双态（Edit = 影子值袋，Play = 活体实例经 get/set 桥；EnterPlay 灌装、ExitPlay 丢弃 = ADR-011 语义不变）。
- **M4 影子值袋**：`scripting::ScriptFieldBag` 不入注册表（ScriptBox 先例）；存储 = `scripts[].fields` JSON 原文 + 惰性解析缓存——装载零丢失（改名期字段原文保留）、lemon-game 纯穿透。
- **M5 通道**：vtable +4（manifest / attach_ex / field_get / field_set）；attach_ex 分段构造（Awake 前落值，Unity 语义），空 fields 与旧槽逐位等价 = 金回放零重录的机械证；get/set = 24B POD 变体 + string 两段式，域线程投递阻塞取果，编辑器特权低频。
- **防线**：装载期字段对账 warn / roundtrip 单测 / attach_ex 时序探针 / 旧档哈希不变 / HandshakeSelfTest 覆盖新槽。
- 槽位账：60→64（弹性 ≤66），距 ADR-018 触发线 72 余 ≥6，不触发拆表。

## 3. 落账清单

ADR-020 + [M8.5.md](../Plans/M8.5/M8.5.md)（总览：现状 14 项 + 批次 ⓪–⑥，估 5–6 代码批）+ [批⓪ 批文件](../Plans/M8.5/2026-10-18-b0-field-metadata-protocol-adr.md) + 04 §2.1/05 §5/06 §1/08 §0 分册注记 + 本条目。互链自检过；零代码改动，构建/回归零跑动（基线 full 26 / 单测 35,012 / script-tests 1,918 / vtable 60 不动）。

## 4. 下一步

- **用户**：ADR-020 D1–D8 追认（批① 开工前）＋ M8 动画系列真人组合走查（既有窗口项，两事独立）。
- **机器侧**：批①（通道底座：vtable +4 + attribute 族 + manifest 导出 + script-tests）按 M8.5.md §2 开工——建议在 M8 收口后连跑（避免两段门禁数字交叉，M8.5.md §3）。

## 追记（批① 开工，2026-10-18 同日）

- 用户开工令"继续开工批①" + D3/D5 点名复核按原案 = **D1–D8 追认生效**（上方"下一步"用户项① 完成）。
- **勘误**：本条目 §2 所写"vtable 尾加 4 槽（60→64）"方向标反（vtable 是 C#→C++ 表；C++ 调 C# 走 UCO 导出）——批① 实现期发现，[ADR-020 追记](../ADR/ADR-020-Script-Field-Metadata-Protocol.md) 与 [批① 批文件](../Plans/M8.5/2026-10-18-b1-channel-foundation.md) §0/§4 已按正口径落账；vtable 维持 60。"24B POD 变体"实为 16B，同批勘误。
